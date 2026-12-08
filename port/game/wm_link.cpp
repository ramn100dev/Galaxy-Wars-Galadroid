// See wm_link.h. The behaviour mirrors NitroSDK 4.2's ARM7 WM sources
// (libraries/wm/src/ARM7: req_*.c, wmsp_indicate.c, wmsp_port.c): the same
// state changes, callback records and order of callbacks, with the radio and
// its timing replaced by UDP messages.

#include "wm_link.h"
#include "wm_layout.h"

#include <dsr/machine.h>

#include <algorithm>
#include <chrono>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <random>
#include <string>
#include <vector>

#if !defined(_WIN32)
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace wmlink {

void apply_setting(Options& options, const std::string& key, const std::string& value) {
    if (key == "off" || (key == "enabled" && value == "0")) options.enabled = false;
    else if (key == "port") options.port = static_cast<std::uint16_t>(std::stoul(value));
    else if (key == "peer") options.peers.push_back(value);
    else if (key == "broadcast") options.broadcast = value != "0";
    else if (key == "log") options.log = value != "0";
    else if (key == "loss") options.loss_percent = static_cast<unsigned>(std::stoul(value));
    else if (key == "delay") options.delay_ms = std::stod(value);
    else if (key == "jitter") options.jitter_ms = std::stod(value);
}

#if defined(_WIN32)
std::unique_ptr<Link> install(dsr::Machine&, const Options&) { return nullptr; }
#else

namespace {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using Mac = std::array<u8, 6>;
using Clock = std::chrono::steady_clock;
namespace L = layout;

constexpr unsigned kTagWm = 10;
constexpr u32 kCallbackControl = 0x027fff96u; // OSSystemWork.wm_callback_control (bit 0: fifo7to9 busy)
constexpr u32 kFifoBufSize = 0x100;
constexpr u32 kLinesPerFrame = 263;
constexpr u32 kRequestDelayLines = 4;           // ~250 us, as if ARM7 took a moment
constexpr u32 kParentMpLine = 260;              // WM_VALARM_COUNT_PARENT_MP
constexpr u32 kBeaconLines = 12 * kLinesPerFrame;
constexpr u32 kParentListLines = 180 * kLinesPerFrame; // forget parents not heard for 3 s
constexpr u32 kLinkTimeoutLines = 180 * kLinesPerFrame;
constexpr u32 kAssocRetryLines = 15 * kLinesPerFrame;
constexpr u32 kAssocGiveUpLines = 180 * kLinesPerFrame;
// On a DS the parent's poll and the children's replies cross the air within the
// same frame, and games count on it: data that turns up a frame late leaves the
// two consoles simulating different games. So at the exchange line each side
// waits for the other (the parent for the replies, a child for the poll), the
// way a DS child's frame is locked to its parent's. Lost datagrams are resent
// while waiting; a peer that stays silent stops the waiting until it is heard again.
constexpr auto kExchangeWait = std::chrono::milliseconds(250);
constexpr auto kExchangeResend = std::chrono::milliseconds(20);
constexpr int kMissesBeforeFreeRun = 2;

enum Api : u16 {
    kInitialize = 0, kReset, kEnd, kEnable, kDisable, kPowerOn, kPowerOff, kSetPParam, kStartParent,
    kEndParent, kStartScan, kEndScan, kStartConnect, kDisconnect, kStartMp, kSetMpData, kEndMp,
    kStartDcf, kSetDcfData, kEndDcf, kSetWepKey, kStartKs, kEndKs, kGetKeySet, kSetGameInfo,
    kSetBeaconInd, kStartTestMode, kStopTestMode, kValarmMp, kSetLifeTime, kMeasureChannel,
    kInitWCounter, kGetWCounter, kSetEntry, kAutoDeAuth, kSetMpParameter, kSetBeaconPeriod,
    kAutoDisconnect, kStartScanEx, kSetWepKeyEx, kSetPsMode, kStartTestRxMode, kStopTestRxMode,
    kIndication = 0x80, kPortSend = 0x81, kPortRecv = 0x82,
};
enum Err : u16 {
    kSuccess = 0, kFailed = 1, kIllegalState = 3, kInvalidParam = 6, kNoChild = 7, kSendQueueFull = 10,
    kNoEntry = 11, kOverMaxEntry = 12, kSendFailed = 15,
};
enum State : u16 {
    kReady = 0, kStop, kIdle, kClass1, kTestMode, kScan, kConnect, kParent, kChild, kMpParent, kMpChild,
};
enum Code : u16 {
    kParentStart = 0, kBeaconSent = 2, kParentNotFound = 4, kParentFound = 5, kConnectStart = 6,
    kConnected = 7, kBeaconLost = 8, kDisconnected = 9, kMpStart = 10, kMpEndInd = 11, kMpInd = 12,
    kMpAckInd = 13, kBeaconRecv = 16, kCodePortSend = 20, kCodePortRecv = 21, kDisconnectedFromMyself = 26,
};
constexpr u16 kReasonDeauthLeaving = 3;
constexpr u16 kReasonInactive = 4;
constexpr u16 kReasonMpLifetime = 0x8001;
constexpr u16 kReasonFromMyself = 0xf001;

constexpr u16 kHeaderVsync = 0x8000, kHeaderDestBitmap = 0x1000, kHeaderSeqFlag = 0x0800;
constexpr u16 kHeaderPortMask = 0x0f00, kHeaderLengthMask = 0x00ff;
constexpr u16 kSeqPortFlag = 0x0008;

// ---- network messages ------------------------------------------------------

enum Msg : u8 { kMsgBeacon = 1, kMsgAssoc, kMsgAssocOk, kMsgAssocNg, kMsgDeauth, kMsgMp, kMsgReply };
constexpr char kMagic[4] = {'G', 'W', 'M', '1'};

struct Writer {
    std::vector<u8> b;
    void u8_(u8 v) { b.push_back(v); }
    void u16_(u16 v) { b.push_back(static_cast<u8>(v)); b.push_back(static_cast<u8>(v >> 8)); }
    void u32_(u32 v) { u16_(static_cast<u16>(v)); u16_(static_cast<u16>(v >> 16)); }
    void bytes(const void* p, std::size_t n) { const u8* s = static_cast<const u8*>(p); b.insert(b.end(), s, s + n); }
};
struct Reader {
    const u8* p;
    std::size_t n, i = 0;
    bool ok = true;
    bool need(std::size_t k) { if (i + k > n) ok = false; return ok; }
    u8 u8_() { return need(1) ? p[i++] : 0; }
    u16 u16_() { if (!need(2)) return 0; u16 v = static_cast<u16>(p[i] | (p[i + 1] << 8)); i += 2; return v; }
    u32 u32_() { u32 lo = u16_(); return lo | (static_cast<u32>(u16_()) << 16); }
    void bytes(void* out, std::size_t k) { if (need(k)) { std::memcpy(out, p + i, k); i += k; } }
    const u8* view(std::size_t k) { if (!need(k)) return nullptr; const u8* v = p + i; i += k; return v; }
};

struct Udp {
    int fd = -1;
    u16 port = 0;
    std::vector<sockaddr_in> extra;  // configured peers
    std::vector<sockaddr_in> bcast;  // broadcast addresses
    u64 bcast_refresh_line = 0;
    bool broadcast = true;
    unsigned loss = 0;
    // Testing: hold datagrams back `delay` ms plus up to `jitter` ms (wall clock, like a real network).
    std::chrono::microseconds delay{0}, jitter{0};
    mutable std::minstd_rand drop{12345};
    struct Held { Clock::time_point due; sockaddr_in to; std::vector<u8> data; };
    mutable std::deque<Held> held;

    bool open(const Options& o) {
        port = o.port;
        broadcast = o.broadcast;
        loss = o.loss_percent;
        delay = std::chrono::microseconds(static_cast<long long>(o.delay_ms * 1000.0));
        jitter = std::chrono::microseconds(static_cast<long long>(o.jitter_ms * 1000.0));
        fd = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (fd < 0) return false;
        int one = 1;
        ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        ::setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
        ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_port = htons(port);
        local.sin_addr.s_addr = htonl(INADDR_ANY);
        if (::bind(fd, reinterpret_cast<sockaddr*>(&local), sizeof local) != 0) {
            ::close(fd);
            fd = -1;
            return false;
        }
        for (const std::string& peer : o.peers) {
            sockaddr_in a{};
            a.sin_family = AF_INET;
            const auto colon = peer.find(':');
            const std::string host = peer.substr(0, colon);
            a.sin_port = htons(colon == std::string::npos ? port : static_cast<u16>(std::stoul(peer.substr(colon + 1))));
            if (::inet_pton(AF_INET, host.c_str(), &a.sin_addr) == 1) extra.push_back(a);
        }
        return true;
    }
    ~Udp() { if (fd >= 0) ::close(fd); }

    void refresh_broadcast() {
        bcast.clear();
        if (!broadcast) return;
        sockaddr_in all{};
        all.sin_family = AF_INET;
        all.sin_port = htons(port);
        all.sin_addr.s_addr = htonl(INADDR_BROADCAST);
        bcast.push_back(all);
        ifaddrs* list = nullptr;
        if (::getifaddrs(&list) != 0) return;
        for (ifaddrs* i = list; i; i = i->ifa_next) {
            if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_BROADCAST) ||
                (i->ifa_flags & IFF_LOOPBACK) || !i->ifa_broadaddr)
                continue;
            sockaddr_in a = *reinterpret_cast<sockaddr_in*>(i->ifa_broadaddr);
            a.sin_port = htons(port);
            bcast.push_back(a);
        }
        ::freeifaddrs(list);
    }
    void send_to(const sockaddr_in& a, const std::vector<u8>& data) const {
        if (loss && drop() % 100 < loss) return;
        if (delay.count() || jitter.count()) {
            // Datagrams may overtake each other with jitter, as on a real network.
            const auto extra = std::chrono::microseconds(jitter.count() ? drop() % (jitter.count() + 1) : 0);
            held.push_back({Clock::now() + delay + extra, a, data});
            return;
        }
        ::sendto(fd, data.data(), data.size(), 0, reinterpret_cast<const sockaddr*>(&a), sizeof a);
    }
    void release_held() {
        const auto now = Clock::now();
        for (auto it = held.begin(); it != held.end();) {
            if (it->due > now) { ++it; continue; }
            ::sendto(fd, it->data.data(), it->data.size(), 0, reinterpret_cast<const sockaddr*>(&it->to), sizeof it->to);
            it = held.erase(it);
        }
    }
    void announce(const std::vector<u8>& data) const {
        for (const auto& a : bcast) send_to(a, data);
        for (const auto& a : extra) send_to(a, data);
    }
};

// ---- the service -----------------------------------------------------------

constexpr u16 kNoSeq = 0xffff;
constexpr u32 kResendCycles = 4;  // frames before an unacknowledged sequential packet goes again

// 15-bit sequence numbers as WM puts them on the air.
bool seq_reached(u16 acked, u16 seq) { return ((acked - seq) & 0x7fffu) < 0x4000u; }

struct SendEntry {
    u16 port = 0, dest = 0, rest = 0, sent = 0;
    u16 sending = 0;                  // non-sequential: destinations it went to this exchange
    u32 data = 0;
    u16 size = 0;
    u32 callback = 0, arg = 0;
    std::array<u16, 16> seq{};        // sequential ports: number per destination aid
    std::array<u32, 16> last_sent{};  // exchange it last went out in, per destination
    SendEntry() { seq.fill(kNoSeq); }
};

struct KnownParent {
    Mac mac{};
    sockaddr_in addr{};
    u32 session = 0;
    u16 channel = 1, beacon_period = 200;
    std::vector<u8> game_info;  // WMGameInfo bytes
    u64 heard = 0;
};

struct ChildLink {
    bool used = false;
    Mac mac{};
    sockaddr_in addr{};
    u64 heard = 0;
    std::vector<u8> poll;     // this cycle's poll datagram, resent until answered
    bool replied = false;     // for the open cycle
    u16 reply_header = 0;
    std::vector<u8> reply;
    std::array<u16, 8> recv_seq{};  // newest in-order sequential packet received, per port
};

class Service final : public Link {
public:
    Service(dsr::Machine& m, const Options& o) : m_(m), opt_(o) {
        std::random_device rd;
        rng_.seed(rd());
        mac_ = {0x00, 0x09, 0xbf, static_cast<u8>(rng_()), static_cast<u8>(rng_()), static_cast<u8>(rng_())};
    }

    bool start() {
        if (!udp_.open(opt_)) return false;
        udp_.refresh_broadcast();
        m_.set_arm9_pxi_hook(kTagWm, [this](u32 word) {
            requests_.push_back({word >> 6, line_ + kRequestDelayLines});
            return true;
        });
        m_.set_scanline_hook([this](unsigned scanline) { on_line(scanline); });
        std::fprintf(stderr, "[wm] wireless service on UDP port %u (MAC %02x:%02x:%02x:%02x:%02x:%02x)\n",
                     opt_.port, mac_[0], mac_[1], mac_[2], mac_[3], mac_[4], mac_[5]);
        return true;
    }

    ~Service() override {
        m_.set_scanline_hook(nullptr);
        m_.set_arm9_pxi_hook(kTagWm, nullptr);
    }

    std::string status_line() const override {
        switch (state()) {
        case kParent: case kMpParent: {
            int n = 0;
            for (const auto& c : children_) n += c.used ? 1 : 0;
            return "host, " + std::to_string(n) + (n == 1 ? " player" : " players");
        }
        case kChild: case kMpChild: return "joined";
        case kScan: return "searching";
        default: return status_ ? "on" : "off";
        }
    }
    bool joined() const override {
        const u16 s = state();
        return s == kChild || s == kMpChild;
    }

private:
    // ---- guest memory ----
    u8 r8(u32 a) { return m_.read8(dsr::CpuId::Arm9, a); }
    u16 r16(u32 a) { return m_.read16(dsr::CpuId::Arm9, a); }
    u32 r32(u32 a) { return m_.read32(dsr::CpuId::Arm9, a); }
    void w8(u32 a, u8 v) { m_.write8(dsr::CpuId::Arm9, a, v); }
    void w16(u32 a, u16 v) { m_.write16(dsr::CpuId::Arm9, a, v); }
    void w32(u32 a, u32 v) { m_.write32(dsr::CpuId::Arm9, a, v); }
    void read_bytes(u32 a, void* out, std::size_t n) { u8* o = static_cast<u8*>(out); for (std::size_t i = 0; i < n; ++i) o[i] = r8(a + static_cast<u32>(i)); }
    void write_bytes(u32 a, const void* in, std::size_t n) { const u8* s = static_cast<const u8*>(in); for (std::size_t i = 0; i < n; ++i) w8(a + static_cast<u32>(i), s[i]); }

    u16 state() const { return status_ ? const_cast<Service*>(this)->r16(status_ + L::Status::state) : static_cast<u16>(kReady); }
    void set_state(u16 s) { w16(status_ + L::Status::state, s); }
    u16 st16(u32 off) { return r16(status_ + off); }
    void st16(u32 off, u16 v) { w16(status_ + off, v); }
    u16 my_aid() { return st16(L::Status::aid); }
    u16 child_bitmap() { return st16(L::Status::child_bitmap); }
    bool mp_on() { return r32(status_ + L::Status::mp_flag) != 0; }

    // ---- callbacks to ARM9 ----
    struct Record {
        std::array<u8, kFifoBufSize> b{};
        void put16(u32 off, u16 v) { b[off] = static_cast<u8>(v); b[off + 1] = static_cast<u8>(v >> 8); }
        void put32(u32 off, u32 v) { put16(off, static_cast<u16>(v)); put16(off + 2, static_cast<u16>(v >> 16)); }
        void put(u32 off, const void* p, std::size_t n) { std::memcpy(&b[off], p, n); }
    };
    static Record record(u16 api, u16 err) {
        Record r;
        r.put16(0, api);
        r.put16(2, err);
        return r;
    }
    void post(const Record& r) {
        callbacks_.push_back(r);
        if (opt_.log) {
            const u16 api = static_cast<u16>(r.b[0] | (r.b[1] << 8));
            const u16 err = static_cast<u16>(r.b[2] | (r.b[3] << 8));
            const bool has_state = api == kStartParent || api == kStartScan || api == kStartConnect ||
                                   api == kStartMp || api == kIndication || api == kPortSend || api == kPortRecv ||
                                   api == kStartScanEx;
            const u32 so = (api == kStartMp || api == kIndication || api == kPortRecv) ? 4 : 8;
            if (has_state)
                std::fprintf(stderr, "[wm] <- cb api=%u err=%u state=%u\n", api, err,
                             static_cast<unsigned>(r.b[so] | (r.b[so + 1] << 8)));
            else
                std::fprintf(stderr, "[wm] <- cb api=%u err=%u\n", api, err);
        }
    }
    void simple(u16 api, u16 err) { post(record(api, err)); }

    bool deliver() {
        if (callbacks_.empty() || !fifo7to9_) return false;
        const u16 control = r16(kCallbackControl);
        if (control & 1u) return false;  // ARM9 still handling the previous record
        const Record& r = callbacks_.front();
        for (u32 i = 0; i < kFifoBufSize; i += 4)
            w32(fifo7to9_ + i, static_cast<u32>(r.b[i] | (r.b[i + 1] << 8) | (r.b[i + 2] << 16) | (r.b[i + 3] << 24)));
        w16(kCallbackControl, static_cast<u16>(control | 1u));
        if (!m_.pxi_send_to_arm9((fifo7to9_ << 6) | kTagWm)) {
            w16(kCallbackControl, control);
            return false;
        }
        callbacks_.pop_front();
        return true;
    }

    // ---- per scanline ----
    void on_line(unsigned scanline) {
        ++line_;
        if (!udp_.held.empty()) udp_.release_held();
        while (!requests_.empty() && requests_.front().due <= line_ && callbacks_.size() < 64) {
            const u32 addr = requests_.front().addr;
            requests_.pop_front();
            handle_request(addr);
        }
        // Every 4 lines (~250 us) while the radio is on; every 64 otherwise.
        const bool radio = status_ && state() >= kIdle;
        if ((line_ & (radio ? 3u : 63u)) == 0) poll_network();
        deliver();
        flush_pending_mp();
        if (!status_) return;
        tick_timers();
        if (scanline == kParentMpLine) {
            if (state() == kMpParent) {
                parent_cycle();
                wait_for_replies();
            } else if (state() == kMpChild) {
                wait_for_poll();
            }
        }
        if (cycle_open_ && callbacks_.empty() && all_replied()) finish_parent_cycle();
    }

    // Sleeps until a datagram may be waiting (or a held test datagram is due), at most until `until`.
    void wait_socket(Clock::time_point until) {
        if (!udp_.held.empty()) {
            for (const auto& h : udp_.held) until = std::min(until, h.due);
        }
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - Clock::now()).count();
        pollfd p{udp_.fd, POLLIN, 0};
        ::poll(&p, 1, static_cast<int>(std::clamp<long long>(left + 1, 0, 1000)));
        if (!udp_.held.empty()) udp_.release_held();
    }

    bool all_replied() const {
        for (u16 aid = 1; aid < 16; ++aid)
            if ((polled_ & (1u << aid)) && children_[aid].used && !children_[aid].replied) return false;
        return true;
    }

    void wait_for_replies() {
        if (!cycle_open_ || parent_misses_ >= kMissesBeforeFreeRun) return;
        const auto start = Clock::now();
        auto resend = start + kExchangeResend;
        while (state() == kMpParent && cycle_open_ && !all_replied()) {
            const auto now = Clock::now();
            if (now - start >= kExchangeWait) {
                ++parent_misses_;
                log("exchange %u: no reply within %lld ms", cycle_, static_cast<long long>(kExchangeWait.count()));
                return;
            }
            if (now >= resend) {
                resend = now + kExchangeResend;
                for (u16 aid = 1; aid < 16; ++aid) {
                    const ChildLink& c = children_[aid];
                    if ((polled_ & (1u << aid)) && c.used && !c.replied && !c.poll.empty()) udp_.send_to(c.addr, c.poll);
                }
            }
            wait_socket(std::min(resend, start + kExchangeWait));
            poll_network();
        }
        note_stall(Clock::now() - start);
    }

    void wait_for_poll() {
        if (seen_cycle_ != waited_cycle_) {  // this frame's poll is already in
            waited_cycle_ = seen_cycle_;
            return;
        }
        if (child_misses_ >= kMissesBeforeFreeRun) return;
        const auto start = Clock::now();
        while (state() == kMpChild && seen_cycle_ == waited_cycle_) {
            if (Clock::now() - start >= kExchangeWait) {
                ++child_misses_;
                log("no poll within %lld ms", static_cast<long long>(kExchangeWait.count()));
                return;
            }
            wait_socket(start + kExchangeWait);
            poll_network();
        }
        waited_cycle_ = seen_cycle_;
        note_stall(Clock::now() - start);
    }

    // Longest wait for the other console over the last second, for the log.
    void note_stall(Clock::duration d) {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(d).count();
        stall_max_ms_ = std::max<long long>(stall_max_ms_, ms);
        if (++stall_frames_ >= 60) {
            if (stall_max_ms_ >= 8) log("longest exchange wait in the last second: %lld ms", stall_max_ms_);
            stall_frames_ = 0;
            stall_max_ms_ = 0;
        }
    }

    void tick_timers() {
        const u16 s = state();
        if ((s == kParent || s == kMpParent) && line_ >= next_beacon_) {
            next_beacon_ = line_ + kBeaconLines;
            send_beacon();
            if (r16(status_ + L::Status::beaconIndicateFlag)) {
                Record r = record(kStartParent, kSuccess);
                r.put16(L::StartParentCallback::state, kBeaconSent);
                post(r);
            }
        }
        if (s == kParent || s == kMpParent) {
            for (u16 aid = 1; aid < 16; ++aid) {
                ChildLink& c = children_[aid];
                if (c.used && line_ - c.heard > kLinkTimeoutLines) {
                    log("child %u timed out", aid);
                    drop_child(aid, kReasonMpLifetime, true, true);
                }
            }
        }
        if ((s == kChild || s == kMpChild) && line_ - parent_heard_ > kLinkTimeoutLines) {
            log("parent lost");
            if (r16(status_ + L::Status::beaconIndicateFlag)) {
                Record r = record(kStartConnect, kSuccess);
                r.put16(L::StartConnectCallback::state, kBeaconLost);
                post(r);
            }
            child_lost(kReasonInactive, true);
        }
        if (assoc_pending_) {
            if (line_ >= assoc_give_up_) {
                assoc_pending_ = false;
                set_state(kIdle);
                Record r = record(kStartConnect, kFailed);
                r.put16(L::StartConnectCallback::state, kConnectStart);
                post(r);
            } else if (line_ >= assoc_retry_) {
                assoc_retry_ = line_ + kAssocRetryLines;
                send_assoc();
            }
        }
        if (scan_pending_ && line_ >= scan_done_) finish_scan();
        if (line_ >= udp_.bcast_refresh_line) {
            udp_.bcast_refresh_line = line_ + 300 * kLinesPerFrame;
            udp_.refresh_broadcast();
        }
    }

    void log(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
        if (!opt_.log) return;
        va_list ap;
        va_start(ap, fmt);
        std::fprintf(stderr, "[wm] ");
        std::vfprintf(stderr, fmt, ap);
        std::fprintf(stderr, "\n");
        va_end(ap);
    }

    // ---- requests ----
    void handle_request(u32 buf) {
        const u16 raw = r16(buf);
        const u16 api = static_cast<u16>(raw & 0x7fffu);
        std::array<u32, 16> a{};
        for (u32 i = 0; i < a.size(); ++i) a[i] = r32(buf + 4 * i);
        if (opt_.log) std::fprintf(stderr, "[wm] -> req api=%u args=%08x %08x %08x %08x\n", api, a[1], a[2], a[3], a[4]);
        w16(buf, static_cast<u16>(api | 0x8000u));  // WM_API_REQUEST_ACCEPTED: ARM9 may reuse the buffer
        switch (api) {
        case kInitialize: case kEnable: enable(api, a); break;
        case kDisable: if (state() != kStop) simple(api, kIllegalState); else { set_state(kReady); simple(api, kSuccess); } break;
        case kPowerOn: power_on(); break;
        case kPowerOff: if (state() != kIdle) simple(api, kIllegalState); else { set_state(kStop); simple(api, kSuccess); } break;
        case kEnd: if (state() != kIdle) simple(api, kIllegalState); else { set_state(kReady); simple(api, kSuccess); } break;
        case kReset: reset(); break;
        case kSetPParam: set_parent_param(a[1]); break;
        case kStartParent: start_parent(); break;
        case kEndParent: end_parent(); break;
        case kStartScan: start_scan(buf, false); break;
        case kStartScanEx: start_scan(buf, true); break;
        case kEndScan: end_scan(); break;
        case kStartConnect: start_connect(buf); break;
        case kDisconnect: disconnect(static_cast<u16>(a[1])); break;
        case kStartMp: start_mp(buf); break;
        case kSetMpData: set_mp_data(a); break;
        case kEndMp: end_mp(); break;
        case kSetGameInfo: set_game_info(a); break;
        case kSetEntry:
            st16(L::Status::pparam + L::ParentParam::entryFlag, static_cast<u16>(a[1]));
            simple(api, kSuccess);
            break;
        case kSetBeaconInd:
            st16(L::Status::beaconIndicateFlag, static_cast<u16>(a[1]));
            simple(api, kSuccess);
            break;
        case kMeasureChannel: measure_channel(buf); break;
        case kSetMpParameter: {
            Record r = record(api, kSuccess);
            r.put32(L::SetMPParameterCallback::mask, r32(buf + 4));
            post(r);
            break;
        }
        default: simple(api, kSuccess); break;  // lifetime, WEP keys, counters, power save...
        }
    }

    void enable(u16 api, const std::array<u32, 16>& a) {
        wm7buf_ = a[1];
        status_ = a[2];
        fifo7to9_ = a[3];
        w32(wm7buf_ + L::Arm7Buf::status, status_);
        w32(wm7buf_ + L::Arm7Buf::fifo7to9, fifo7to9_);
        // WMSPi_CommonInit
        w32(status_ + L::Status::mp_flag, 0);
        st16(L::Status::child_bitmap, 0);
        st16(L::Status::mp_readyBitmap, 0);
        st16(L::Status::beaconIndicateFlag, 0);
        st16(L::Status::mp_minFreq, 1);
        st16(L::Status::mp_freq, 1);
        st16(L::Status::mp_maxFreq, 6);
        st16(L::Status::mp_current_minFreq, 1);
        st16(L::Status::mp_current_freq, 1);
        st16(L::Status::mp_current_maxFreq, 6);
        st16(L::Status::mp_parentVCount, 260);
        st16(L::Status::mp_childVCount, 240);
        st16(L::Status::mp_parentInterval, 1000);
        w32(status_ + L::Status::miscFlags, a[4]);
        reset_sizes();
        set_state(api == kInitialize ? kIdle : kStop);
        if (api == kInitialize) set_radio_info();
        simple(api, kSuccess);
    }

    void set_radio_info() {
        st16(L::Status::enableChannel, 0x3ffe);   // channels 1-13
        st16(L::Status::allowedChannel, 0x1041);  // 1, 7 and 13, as WMSP_GetAllowedChannel gives
        write_bytes(status_ + L::Status::MacAddress, mac_.data(), 6);
        st16(L::Status::rate, 2);
        st16(L::Status::linkLevel, 3);
    }

    void power_on() {
        if (state() != kStop) return simple(kPowerOn, kIllegalState);
        set_radio_info();
        set_state(kIdle);
        simple(kPowerOn, kSuccess);
    }

    void reset_sizes() {
        for (u32 off : {L::Status::mp_sendSize, L::Status::mp_recvSize, L::Status::mp_parentSize,
                        L::Status::mp_childSize, L::Status::mp_maxSendSize, L::Status::mp_maxRecvSize,
                        L::Status::mp_parentMaxSize, L::Status::mp_childMaxSize})
            st16(off, 0);
    }
    void set_parent_max(u16 size) {
        size = std::min<u16>(size, 0x200);
        st16(L::Status::mp_parentSize, size);
        st16(L::Status::mp_parentMaxSize, size);
        const u16 total = static_cast<u16>(size + 4);
        if (my_aid() == 0) { st16(L::Status::mp_maxSendSize, total); st16(L::Status::mp_sendSize, total); }
        else { st16(L::Status::mp_maxRecvSize, total); st16(L::Status::mp_recvSize, total); }
    }
    void set_child_max(u16 size) {
        size = std::min<u16>(size, 0x200);
        st16(L::Status::mp_childSize, size);
        st16(L::Status::mp_childMaxSize, size);
        const u16 total = static_cast<u16>(size + 2);
        if (my_aid() == 0) { st16(L::Status::mp_maxRecvSize, total); st16(L::Status::mp_recvSize, total); }
        else { st16(L::Status::mp_maxSendSize, total); st16(L::Status::mp_sendSize, total); }
    }

    void reset() {
        const u16 s = state();
        if (s == kParent || s == kMpParent) {
            for (u16 aid = 1; aid < 16; ++aid)
                if (children_[aid].used) drop_child(aid, kReasonFromMyself, false, true);
            st16(L::Status::pparam + L::ParentParam::entryFlag, 0);
        } else if (s == kChild || s == kMpChild || assoc_pending_) {
            if (s == kChild || s == kMpChild) send_deauth(parent_.addr, my_aid(), kReasonDeauthLeaving);
            assoc_pending_ = false;
        }
        stop_mp(false);
        scan_pending_ = false;
        st16(L::Status::child_bitmap, 0);
        st16(L::Status::mp_readyBitmap, 0);
        st16(L::Status::beaconIndicateFlag, 0);
        st16(L::Status::aid, 0);
        reset_sizes();
        set_state(kIdle);
        simple(kReset, kSuccess);
    }

    // ---- parent ----
    void set_parent_param(u32 param) {
        u8 bytes[L::ParentParam::kSize];
        read_bytes(param, bytes, sizeof bytes);
        write_bytes(status_ + L::Status::pparam, bytes, sizeof bytes);
        simple(kSetPParam, kSuccess);
    }

    void set_game_info(const std::array<u32, 16>& a) {
        const u32 pp = status_ + L::Status::pparam;
        w32(pp + L::ParentParam::userGameInfo, a[1]);
        w16(pp + L::ParentParam::userGameInfoLength, static_cast<u16>(a[2]));
        w32(pp + L::ParentParam::ggid, a[3]);
        w16(pp + L::ParentParam::tgid, static_cast<u16>(a[4]));
        const u8 attr = static_cast<u8>(a[5]);
        w16(pp + L::ParentParam::entryFlag, attr & 1 ? 1 : 0);
        w16(pp + L::ParentParam::multiBootFlag, attr & 2 ? 1 : 0);
        w16(pp + L::ParentParam::KS_Flag, attr & 4 ? 1 : 0);
        w16(pp + L::ParentParam::CS_Flag, attr & 8 ? 1 : 0);
        simple(kSetGameInfo, kSuccess);
        if (state() == kParent || state() == kMpParent) send_beacon();
    }

    std::vector<u8> game_info() {  // WMSP_CopyParentParam
        const u32 pp = status_ + L::Status::pparam;
        const u16 user_len = std::min<u16>(r16(pp + L::ParentParam::userGameInfoLength), 112);
        std::vector<u8> gi(16 + ((user_len + 1u) & ~1u), 0);
        auto put16 = [&](u32 off, u16 v) { gi[off] = static_cast<u8>(v); gi[off + 1] = static_cast<u8>(v >> 8); };
        put16(L::GameInfo::magicNumber, 1);
        gi[L::GameInfo::ver] = 1;
        gi[L::GameInfo::platform] = 0;
        const u32 ggid = r32(pp + L::ParentParam::ggid);
        put16(L::GameInfo::ggid, static_cast<u16>(ggid));
        put16(L::GameInfo::ggid + 2, static_cast<u16>(ggid >> 16));
        put16(L::GameInfo::tgid, r16(pp + L::ParentParam::tgid));
        gi[L::GameInfo::userGameInfoLength] = static_cast<u8>(user_len);
        gi[0xb] = static_cast<u8>((r16(pp + L::ParentParam::entryFlag) ? 1 : 0) |
                                  (r16(pp + L::ParentParam::multiBootFlag) ? 2 : 0) |
                                  (r16(pp + L::ParentParam::KS_Flag) ? 4 : 0));
        const u16 pmax = r16(pp + L::ParentParam::parentMaxSize);
        const u16 cmax = r16(pp + L::ParentParam::childMaxSize);
        put16(L::GameInfo::parentMaxSize, pmax);
        put16(L::GameInfo::childMaxSize, r16(pp + L::ParentParam::multiBootFlag) && cmax >= 8 ? 8 : cmax);
        const u32 user = r32(pp + L::ParentParam::userGameInfo);
        if (user && user_len) read_bytes(user, gi.data() + 16, (user_len + 1u) & ~1u);
        return gi;
    }

    void start_parent() {
        if (state() != kIdle) {
            Record r = record(kStartParent, kIllegalState);
            r.put16(L::StartParentCallback::state, kParentStart);
            return post(r);
        }
        st16(L::Status::aid, 0);
        st16(L::Status::pwrMgtMode, 1);
        st16(L::Status::child_bitmap, 0);
        st16(L::Status::mp_readyBitmap, 0);
        for (auto& c : children_) c = ChildLink{};
        session_ = static_cast<u32>(rng_());
        const u32 pp = status_ + L::Status::pparam;
        const bool ks = r16(pp + L::ParentParam::KS_Flag) != 0;
        set_parent_max(static_cast<u16>(r16(pp + L::ParentParam::parentMaxSize) + (ks ? 36 + 6 : 0)));
        set_child_max(static_cast<u16>(r16(pp + L::ParentParam::childMaxSize) + (ks ? 2 + 4 : 0)));
        set_state(kParent);
        Record r = record(kStartParent, kSuccess);
        r.put16(L::StartParentCallback::state, kParentStart);
        r.put16(L::StartParentCallback::parentSize, st16(L::Status::mp_parentSize));
        r.put16(L::StartParentCallback::childSize, st16(L::Status::mp_childSize));
        post(r);
        st16(L::Status::beaconIndicateFlag, 1);
        next_beacon_ = line_;
        log("parent started: ggid=%08x tgid=%u channel=%u max=%u/%u entries=%u", r32(pp + L::ParentParam::ggid),
            r16(pp + L::ParentParam::tgid), r16(pp + L::ParentParam::channel), r16(pp + L::ParentParam::parentMaxSize),
            r16(pp + L::ParentParam::childMaxSize), r16(pp + L::ParentParam::maxEntry));
    }

    void end_parent() {
        if (state() != kParent) {
            Record r = record(kEndParent, kIllegalState);
            return post(r);
        }
        st16(L::Status::beaconIndicateFlag, 0);
        st16(L::Status::pparam + L::ParentParam::entryFlag, 0);
        for (u16 aid = 1; aid < 16; ++aid)
            if (children_[aid].used) drop_child(aid, kReasonFromMyself, false, true);
        reset_sizes();
        set_state(kIdle);
        simple(kEndParent, kSuccess);
    }

    void send_beacon() {
        Writer w = header(kMsgBeacon);
        const u32 pp = status_ + L::Status::pparam;
        w.u32_(session_);
        w.u16_(r16(pp + L::ParentParam::channel));
        w.u16_(r16(pp + L::ParentParam::beaconPeriod));
        const std::vector<u8> gi = game_info();
        w.u16_(static_cast<u16>(gi.size()));
        w.bytes(gi.data(), gi.size());
        udp_.announce(w.b);
        for (const auto& c : children_)
            if (c.used) udp_.send_to(c.addr, w.b);
    }

    u16 free_aid() {
        const u16 max_entry = std::min<u16>(st16(L::Status::pparam + L::ParentParam::maxEntry), 15);
        for (u16 aid = 1; aid <= max_entry; ++aid)
            if (!children_[aid].used) return aid;
        return 0;
    }

    void on_assoc(const Mac& from, const sockaddr_in& addr, Reader& rd) {
        const u32 session = rd.u32_();
        u8 ssid[24];
        rd.bytes(ssid, sizeof ssid);
        if (!rd.ok || session != session_ || (state() != kParent && state() != kMpParent)) return;
        for (u16 aid = 1; aid < 16; ++aid) {  // a retry of an accepted request
            if (children_[aid].used && children_[aid].mac == from) return send_assoc_ok(addr, aid);
        }
        const u32 pp = status_ + L::Status::pparam;
        const u16 aid = r16(pp + L::ParentParam::entryFlag) ? free_aid() : 0;
        if (aid == 0) {
            Writer w = header(kMsgAssocNg);
            w.u32_(session_);
            w.u16_(r16(pp + L::ParentParam::entryFlag) ? 2 : 1);
            udp_.send_to(addr, w.b);
            return;
        }
        ChildLink& c = children_[aid];
        c = ChildLink{};
        c.used = true;
        c.mac = from;
        c.addr = addr;
        c.heard = line_;
        c.recv_seq.fill(kNoSeq);
        st16(L::Status::child_bitmap, static_cast<u16>(child_bitmap() | (1u << aid)));
        st16(L::Status::mp_readyBitmap, static_cast<u16>(st16(L::Status::mp_readyBitmap) & ~(1u << aid)));
        write_bytes(status_ + L::Status::childMacAddress + 6u * (aid - 1u), from.data(), 6);
        send_seq_[aid].fill(0);
        parent_misses_ = 0;
        send_assoc_ok(addr, aid);
        Record r = record(kStartParent, kSuccess);
        r.put16(L::StartParentCallback::state, kConnected);
        r.put(L::StartParentCallback::macAddress, from.data(), 6);
        r.put16(L::StartParentCallback::aid, aid);
        r.put(L::StartParentCallback::ssid, ssid, sizeof ssid);
        r.put16(L::StartParentCallback::parentSize, st16(L::Status::mp_parentSize));
        r.put16(L::StartParentCallback::childSize, st16(L::Status::mp_childSize));
        post(r);
        log("child %u connected", aid);
    }

    void send_assoc_ok(const sockaddr_in& addr, u16 aid) {
        Writer w = header(kMsgAssocOk);
        w.u32_(session_);
        w.u16_(aid);
        udp_.send_to(addr, w.b);
    }

    // Removes a child: `indicate` = DISCONNECTED (peer left / timeout) instead of
    // DISCONNECTED_FROM_MYSELF; `tell` sends it a deauth.
    void drop_child(u16 aid, u16 reason, bool indicate, bool tell) {
        ChildLink& c = children_[aid];
        if (!c.used) return;
        if (tell) send_deauth(c.addr, aid, reason == kReasonFromMyself ? kReasonDeauthLeaving : reason);
        const Mac mac = c.mac;
        c = ChildLink{};
        const u16 bit = static_cast<u16>(1u << aid);
        st16(L::Status::child_bitmap, static_cast<u16>(child_bitmap() & ~bit));
        st16(L::Status::mp_readyBitmap, static_cast<u16>(st16(L::Status::mp_readyBitmap) & ~bit));
        const u8 zero[6]{};
        write_bytes(status_ + L::Status::childMacAddress + 6u * (aid - 1u), zero, 6);
        Record r = record(kStartParent, kSuccess);
        r.put16(L::StartParentCallback::state, indicate ? kDisconnected : kDisconnectedFromMyself);
        r.put16(L::StartParentCallback::reason, indicate ? reason : kReasonFromMyself);
        r.put16(L::StartParentCallback::aid, aid);
        r.put(L::StartParentCallback::macAddress, mac.data(), 6);
        r.put16(L::StartParentCallback::parentSize, st16(L::Status::mp_parentSize));
        r.put16(L::StartParentCallback::childSize, st16(L::Status::mp_childSize));
        post(r);
        clean_queue(bit);
        log("child %u removed (reason %#x)", aid, reason);
    }

    void send_deauth(const sockaddr_in& addr, u16 aid, u16 reason) {
        Writer w = header(kMsgDeauth);
        w.u32_(session_);
        w.u16_(aid);
        w.u16_(reason);
        udp_.send_to(addr, w.b);
    }

    void disconnect(u16 bitmap) {
        const u16 s = state();
        u16 done = 0;
        if (s == kParent || s == kMpParent) {
            for (u16 aid = 1; aid < 16; ++aid)
                if ((bitmap & (1u << aid)) && children_[aid].used) {
                    drop_child(aid, kReasonFromMyself, false, true);
                    done = static_cast<u16>(done | (1u << aid));
                }
        } else if (s == kChild || s == kMpChild) {
            send_deauth(parent_.addr, my_aid(), kReasonDeauthLeaving);
            child_lost(kReasonFromMyself, false);
            done = 1;
        } else {
            Record r = record(kDisconnect, kIllegalState);
            r.put16(L::DisconnectCallback::tryBitmap, bitmap);
            return post(r);
        }
        Record r = record(kDisconnect, kSuccess);
        r.put16(L::DisconnectCallback::tryBitmap, bitmap);
        r.put16(L::DisconnectCallback::disconnectedBitmap, done);
        post(r);
    }

    // ---- scanning and joining ----
    void on_beacon(const Mac& from, const sockaddr_in& addr, Reader& rd) {
        KnownParent p;
        p.mac = from;
        p.addr = addr;
        p.session = rd.u32_();
        p.channel = rd.u16_();
        p.beacon_period = rd.u16_();
        const u16 len = rd.u16_();
        if (!rd.ok || len > 128) return log("bad beacon (len %u)", len);
        p.game_info.resize(len);
        rd.bytes(p.game_info.data(), len);
        if (!rd.ok) return;
        p.heard = line_;
        auto it = std::find_if(parents_.begin(), parents_.end(), [&](const KnownParent& k) { return k.mac == from; });
        if (it == parents_.end()) parents_.push_back(p);
        else *it = p;
        const u16 s = state();
        if ((s == kChild || s == kMpChild) && from == parent_.mac) {
            parent_heard_ = line_;
            parent_.addr = addr;
            if (r16(status_ + L::Status::beaconIndicateFlag)) {
                Record r = record(kIndication, kSuccess);
                r.put16(L::BeaconRecvIndCallback::state, kBeaconRecv);
                r.put16(L::BeaconRecvIndCallback::tgid, gi16(p.game_info, L::GameInfo::tgid));
                r.put16(L::BeaconRecvIndCallback::wmstate, s);
                r.put16(L::BeaconRecvIndCallback::gameInfoLength, len);
                r.put(L::BeaconRecvIndCallback::gameInfo, p.game_info.data(), len);
                post(r);
            }
        }
    }
    static u16 gi16(const std::vector<u8>& gi, u32 off) {
        return off + 1 < gi.size() ? static_cast<u16>(gi[off] | (gi[off + 1] << 8)) : 0;
    }

    void start_scan(u32 req, bool ex) {
        const u16 s = state();
        const u16 api = ex ? kStartScanEx : kStartScan;
        if (s != kIdle && s != kClass1 && s != kScan) {
            Record r = record(api, kIllegalState);
            r.put16(ex ? L::StartScanExCallback::state : L::StartScanCallback::state, kParentNotFound);
            return post(r);
        }
        scan_ex_ = ex;
        scan_buf_ = r32(req + (ex ? L::StartScanExReq::scanBuf : L::StartScanReq::scanBuf));
        scan_buf_size_ = ex ? r16(req + L::StartScanExReq::scanBufSize) : L::BssDesc::kSize;
        scan_channel_ = ex ? 0 : r16(req + L::StartScanReq::channel);
        scan_channel_list_ = ex ? r16(req + L::StartScanExReq::channelList) : 0;
        const u16 ms = r16(req + (ex ? L::StartScanExReq::maxChannelTime : L::StartScanReq::maxChannelTime));
        w32(status_ + L::Status::pInfoBuf, scan_buf_);
        st16(L::Status::scan_channel, scan_channel_);
        set_state(kScan);
        scan_pending_ = true;
        // The real scan listens maxChannelTime ms per channel; never return before the
        // beacon interval so a running parent is found on the first pass.
        const u32 lines = std::max<u32>(static_cast<u32>(ms) * kLinesPerFrame * 60u / 1000u, 4u * kLinesPerFrame);
        scan_done_ = line_ + std::min<u32>(lines, 60u * kLinesPerFrame);
    }

    void write_bss(u32 at, const KnownParent& p) {
        u8 b[L::BssDesc::kSize]{};
        auto put16 = [&](u32 off, u16 v) { b[off] = static_cast<u8>(v); b[off + 1] = static_cast<u8>(v >> 8); };
        const u16 gil = static_cast<u16>(p.game_info.size());
        put16(L::BssDesc::length, static_cast<u16>((0x40 + gil + 1) / 2));
        put16(L::BssDesc::rssi, 0x60);
        std::memcpy(b + L::BssDesc::bssid, p.mac.data(), 6);
        put16(L::BssDesc::ssidLength, 32);
        put16(L::BssDesc::ssid, gi16(p.game_info, L::GameInfo::ggid));
        put16(L::BssDesc::ssid + 2, gi16(p.game_info, L::GameInfo::ggid + 2));
        put16(L::BssDesc::ssid + 4, gi16(p.game_info, L::GameInfo::tgid));
        put16(L::BssDesc::capaInfo, 0x0021);
        put16(L::BssDesc::rateSet, 0x0003);
        put16(L::BssDesc::rateSet + 2, 0x0003);
        put16(L::BssDesc::beaconPeriod, p.beacon_period);
        put16(L::BssDesc::dtimPeriod, 1);
        put16(L::BssDesc::channel, p.channel);
        put16(L::BssDesc::gameInfoLength, gil);
        std::memcpy(b + L::BssDesc::gameInfo, p.game_info.data(), std::min<std::size_t>(gil, 0x80));
        write_bytes(at, b, sizeof b);
    }

    std::vector<const KnownParent*> live_parents() {
        std::vector<const KnownParent*> out;
        for (const auto& p : parents_)
            if (line_ - p.heard < kParentListLines && p.game_info.size() >= 16) out.push_back(&p);
        return out;
    }

    void finish_scan() {
        scan_pending_ = false;
        if (state() != kScan) return;
        const auto found = live_parents();
        if (!scan_ex_) {
            Record r = record(kStartScan, kSuccess);
            if (found.empty() || !scan_buf_) {
                r.put16(L::StartScanCallback::state, kParentNotFound);
                r.put16(L::StartScanCallback::channel, scan_channel_);
            } else {
                const KnownParent& p = *found[scan_round_++ % found.size()];
                write_bss(scan_buf_, p);
                r.put16(L::StartScanCallback::state, kParentFound);
                r.put16(L::StartScanCallback::channel, p.channel);
                r.put16(L::StartScanCallback::linkLevel, 3);
                r.put16(L::StartScanCallback::ssidLength, 32);
                r.put(L::StartScanCallback::macAddress, p.mac.data(), 6);
                const u16 ssid[3] = {gi16(p.game_info, L::GameInfo::ggid), gi16(p.game_info, L::GameInfo::ggid + 2),
                                     gi16(p.game_info, L::GameInfo::tgid)};
                r.put(L::StartScanCallback::ssid, ssid, sizeof ssid);
                r.put16(L::StartScanCallback::gameInfoLength, static_cast<u16>(p.game_info.size()));
                r.put(L::StartScanCallback::gameInfo, p.game_info.data(), p.game_info.size());
            }
            return post(r);
        }
        Record r = record(kStartScanEx, kSuccess);
        r.put16(L::StartScanExCallback::channelList, scan_channel_list_);
        u32 at = scan_buf_;
        u16 count = 0;
        for (const KnownParent* p : found) {
            if (count >= 16 || !scan_buf_ || at + L::BssDesc::kSize > scan_buf_ + scan_buf_size_) break;
            write_bss(at, *p);
            r.put32(L::StartScanExCallback::bssDesc + 4u * count, at);
            r.put16(L::StartScanExCallback::linkLevel + 2u * count, 3);
            at += L::BssDesc::kSize;
            ++count;
        }
        r.put16(L::StartScanExCallback::state, count ? kParentFound : kParentNotFound);
        r.put16(L::StartScanExCallback::bssDescCount, count);
        post(r);
    }

    void end_scan() {
        if (state() != kScan) return simple(kEndScan, kIllegalState);
        scan_pending_ = false;
        set_state(kIdle);
        simple(kEndScan, kSuccess);
    }

    void start_connect(u32 req) {
        if (state() != kIdle) {
            Record r = record(kStartConnect, kIllegalState);
            r.put16(L::StartConnectCallback::state, kConnectStart);
            return post(r);
        }
        const u32 info = r32(req + L::StartConnectReq::pInfo);
        u8 bss[L::BssDesc::kSize];
        read_bytes(info, bss, sizeof bss);
        write_bytes(wm7buf_ + L::Arm7Buf::connectPInfo, bss, sizeof bss);
        Mac mac;
        std::memcpy(mac.data(), bss + L::BssDesc::bssid, 6);
        const u16 gil = static_cast<u16>(bss[L::BssDesc::gameInfoLength] | (bss[L::BssDesc::gameInfoLength + 1] << 8));
        const u8 attr = bss[L::BssDesc::gameInfo + 0xb];
        if (gil >= 16 && !(attr & 1)) {
            Record r = record(kStartConnect, kNoEntry);
            r.put16(L::StartConnectCallback::state, kConnectStart);
            return post(r);
        }
        auto it = std::find_if(parents_.begin(), parents_.end(), [&](const KnownParent& k) { return k.mac == mac; });
        if (it == parents_.end()) {
            Record r = record(kStartConnect, kFailed);
            r.put16(L::StartConnectCallback::state, kConnectStart);
            return post(r);
        }
        parent_ = *it;
        read_bytes(req + L::StartConnectReq::ssid, child_ssid_.data(), child_ssid_.size());
        Record r = record(kStartConnect, kSuccess);
        r.put16(L::StartConnectCallback::state, kConnectStart);
        post(r);
        set_state(kClass1);
        assoc_pending_ = true;
        assoc_retry_ = line_ + kAssocRetryLines;
        assoc_give_up_ = line_ + kAssocGiveUpLines;
        send_assoc();
    }

    void send_assoc() {
        Writer w = header(kMsgAssoc);
        w.u32_(parent_.session);
        w.bytes(child_ssid_.data(), child_ssid_.size());
        udp_.send_to(parent_.addr, w.b);
    }

    void on_assoc_ok(const Mac& from, Reader& rd) {
        const u32 session = rd.u32_();
        const u16 aid = rd.u16_();
        if (!rd.ok || !assoc_pending_ || from != parent_.mac || session != parent_.session || aid == 0 || aid > 15) return;
        assoc_pending_ = false;
        st16(L::Status::aid, aid);
        st16(L::Status::curr_tgid, gi16(parent_.game_info, L::GameInfo::tgid));
        write_bytes(status_ + L::Status::parentMacAddress, parent_.mac.data(), 6);
        st16(L::Status::linkLevel, 3);
        st16(L::Status::pwrMgtMode, 1);  // WL_CMDLABEL_PMG_CONT_ACT: WMi_StartMP refuses a child without it
        st16(L::Status::child_bitmap, 1);
        st16(L::Status::mp_readyBitmap, 1);
        set_state(kChild);
        const u8 attr = parent_.game_info.size() > 0xb ? parent_.game_info[0xb] : 0;
        const bool ks = (attr & 4) != 0;
        set_parent_max(static_cast<u16>(gi16(parent_.game_info, L::GameInfo::parentMaxSize) + (ks ? 42 : 0)));
        set_child_max(static_cast<u16>(gi16(parent_.game_info, L::GameInfo::childMaxSize) + (ks ? 6 : 0)));
        st16(L::Status::beaconIndicateFlag, 1);
        parent_heard_ = line_;
        parent_recv_seq_.fill(kNoSeq);
        send_seq_[0].fill(0);
        last_frame_cycle_ = 0;
        last_reply_.clear();
        seen_cycle_ = waited_cycle_ = 0;
        child_misses_ = 0;
        Record r = record(kStartConnect, kSuccess);
        r.put16(L::StartConnectCallback::state, kConnected);
        r.put16(L::StartConnectCallback::aid, aid);
        r.put(L::StartConnectCallback::macAddress, parent_.mac.data(), 6);
        r.put16(L::StartConnectCallback::parentSize, st16(L::Status::mp_parentSize));
        r.put16(L::StartConnectCallback::childSize, st16(L::Status::mp_childSize));
        post(r);
        log("joined as child %u", aid);
    }

    void on_assoc_ng(const Mac& from, Reader& rd) {
        const u32 session = rd.u32_();
        const u16 why = rd.u16_();
        if (!rd.ok || !assoc_pending_ || from != parent_.mac || session != parent_.session) return;
        assoc_pending_ = false;
        set_state(kIdle);
        Record r = record(kStartConnect, why == 2 ? kOverMaxEntry : kNoEntry);
        r.put16(L::StartConnectCallback::state, kConnectStart);
        post(r);
    }

    void on_deauth(const Mac& from, Reader& rd) {
        const u32 session = rd.u32_();
        const u16 aid = rd.u16_();
        const u16 reason = rd.u16_();
        if (!rd.ok) return;
        const u16 s = state();
        if ((s == kParent || s == kMpParent) && session == session_ && aid >= 1 && aid < 16 &&
            children_[aid].used && children_[aid].mac == from)
            drop_child(aid, reason, true, false);
        else if ((s == kChild || s == kMpChild) && from == parent_.mac && session == parent_.session)
            child_lost(reason, true);
    }

    // The child side of a broken link: `indicate` = DISCONNECTED (parent gone)
    // instead of DISCONNECTED_FROM_MYSELF.
    void child_lost(u16 reason, bool indicate) {
        stop_mp(false);
        clean_queue(1);
        st16(L::Status::child_bitmap, 0);
        st16(L::Status::mp_readyBitmap, 0);
        st16(L::Status::beaconIndicateFlag, 0);
        Record r = record(kStartConnect, kSuccess);
        r.put16(L::StartConnectCallback::state, indicate ? kDisconnected : kDisconnectedFromMyself);
        r.put16(L::StartConnectCallback::reason, indicate ? reason : kReasonFromMyself);
        r.put16(L::StartConnectCallback::aid, my_aid());
        r.put(L::StartConnectCallback::macAddress, parent_.mac.data(), 6);
        r.put16(L::StartConnectCallback::parentSize, st16(L::Status::mp_parentSize));
        r.put16(L::StartConnectCallback::childSize, st16(L::Status::mp_childSize));
        reset_sizes();
        set_state(indicate ? kClass1 : kIdle);
        post(r);
    }

    // ---- MP ----
    void start_mp(u32 req) {
        const u16 s = state();
        if (s != kParent && s != kChild) {
            Record r = record(kStartMp, kIllegalState);
            r.put16(L::StartMPCallback::state, kMpStart);
            return post(r);
        }
        const u32 recv = r32(req + L::StartMPReq::recvBuf);
        const u32 recv_size = r32(req + L::StartMPReq::recvBufSize);
        st16(L::Status::mp_recvBufSel, 0);
        st16(L::Status::mp_recvBufSize, static_cast<u16>(recv_size));
        w32(status_ + L::Status::mp_recvBuf, recv);
        w32(status_ + L::Status::mp_recvBuf + 4, recv + recv_size);
        w32(status_ + L::Status::mp_sendBuf, r32(req + L::StartMPReq::sendBuf));
        st16(L::Status::mp_sendBufSize, static_cast<u16>(r32(req + L::StartMPReq::sendBufSize)));
        const u32 param = req + L::StartMPReq::param;
        const u32 mask = r32(param + L::MPParam::mask);
        if (mask & 0x0008) st16(L::Status::mp_parentSize, r16(param + L::MPParam::parentSize));
        if (mask & 0x0010) st16(L::Status::mp_childSize, r16(param + L::MPParam::childSize));
        for (auto& q : queue_) q.clear();
        cycle_ = 0;
        cycle_open_ = false;
        w32(status_ + L::Status::mp_flag, 1);
        set_state(s == kParent ? kMpParent : kMpChild);
        Record r = record(kStartMp, kSuccess);
        r.put16(L::StartMPCallback::state, kMpStart);
        post(r);
        log("MP started (%s), recv %08x x2 size %u", s == kParent ? "parent" : "child", recv, recv_size);
    }

    void stop_mp(bool callback_end) {
        if (status_ && mp_on()) {
            w32(status_ + L::Status::mp_flag, 0);
            clean_queue(0xffff);
            if (state() == kMpParent) set_state(kParent);
            if (state() == kMpChild) set_state(kChild);
        }
        cycle_open_ = false;
        if (callback_end) simple(kEndMp, kSuccess);
    }

    void end_mp() {
        const u16 s = state();
        if (s != kMpParent && s != kMpChild) return simple(kEndMp, kIllegalState);
        stop_mp(true);
    }

    void set_mp_data(const std::array<u32, 16>& a) {
        const u32 data = a[1];
        const u16 size = static_cast<u16>(a[2]);
        u16 dest = static_cast<u16>(a[3]);
        const u16 port = static_cast<u16>(a[4]);
        const u16 prio = static_cast<u16>(std::min<u32>(a[5], 3));
        const u32 cb = a[6], arg = a[7];
        if (my_aid() != 0) dest = 1;
        const u16 children = child_bitmap();
        u16 err;
        if (!mp_on()) err = kIllegalState;
        else if ((dest & children) == 0) err = kSuccess;
        else if (size == 0 || size + ((port & kSeqPortFlag) ? 2 : 0) > 0x204) err = kInvalidParam;
        else if (queued() >= 32) err = kSendQueueFull;
        else {
            SendEntry e;
            e.port = port;
            e.dest = dest;
            e.rest = static_cast<u16>(dest & children);
            e.data = data;
            e.size = size;
            e.callback = cb;
            e.arg = arg;
            queue_[prio].push_back(e);
            return;
        }
        SendEntry e;
        e.port = port;
        e.dest = dest;
        e.rest = err == kSendQueueFull ? static_cast<u16>(dest & children) : 0;
        e.data = data;
        e.size = size;
        e.callback = cb;
        e.arg = arg;
        port_send_callback(e, err);
    }

    std::size_t queued() const {
        std::size_t n = 0;
        for (const auto& q : queue_) n += q.size();
        return n;
    }

    void port_send_callback(const SendEntry& e, u16 err) {
        Record r = record(kPortSend, err);
        r.put16(L::PortSendCallback::state, kCodePortSend);
        r.put16(L::PortSendCallback::port, e.port);
        r.put16(L::PortSendCallback::destBitmap, e.dest);
        r.put16(L::PortSendCallback::restBitmap, e.rest);
        r.put16(L::PortSendCallback::sentBitmap, e.sent);
        r.put32(L::PortSendCallback::data, e.data);
        r.put16(0x18 /* size (a union in the SDK header) */, e.size);
        u16 seq = kNoSeq;
        for (u16 v : e.seq) if (v != kNoSeq) { seq = static_cast<u16>(v << 1); break; }
        r.put16(L::PortSendCallback::seqNo, seq);
        r.put32(L::PortSendCallback::callback, e.callback);
        r.put32(L::PortSendCallback::arg, e.arg);
        const bool parent = my_aid() == 0;
        r.put16(L::PortSendCallback::maxSendDataSize, st16(parent ? L::Status::mp_parentSize : L::Status::mp_childSize));
        r.put16(L::PortSendCallback::maxRecvDataSize, st16(parent ? L::Status::mp_childSize : L::Status::mp_parentSize));
        post(r);
    }

    // Drops `bitmap` from every queued entry; finished entries report back.
    void clean_queue(u16 bitmap) {
        for (auto& q : queue_) {
            for (auto it = q.begin(); it != q.end();) {
                it->rest = static_cast<u16>(it->rest & ~bitmap);
                it->sending = static_cast<u16>(it->sending & ~bitmap);
                if (it->rest == 0) {
                    port_send_callback(*it, it->sent ? kSuccess : kSendFailed);
                    it = q.erase(it);
                } else {
                    ++it;
                }
            }
        }
    }

    // WmspMakePortPacket, for one destination (each peer gets its own datagram):
    // the first packet's header goes in wmHeader and its contents first, later
    // packets carry their own header, sequential ports add a sequence number.
    std::vector<u8> make_frame(u16 to_aid, u16& wm_header, u32 cycle) {
        std::vector<u8> out;
        wm_header = 0;
        const u16 bit = static_cast<u16>(1u << to_aid);
        const u32 limit = st16(L::Status::mp_sendSize);
        bool first = true;
        for (auto& q : queue_) {
            for (SendEntry& e : q) {
                if (!(e.rest & bit)) continue;
                const bool seq = (e.port & kSeqPortFlag) != 0;
                if (seq && e.last_sent[to_aid] && cycle - e.last_sent[to_aid] < kResendCycles) continue;
                if (!seq && (e.sending & bit)) continue;
                const u32 len = (e.size + 1u) & ~1u;
                const u32 bytes = len + (seq ? 2 : 0) + (first ? 0 : 2);
                if (out.size() + bytes > limit) continue;
                const u16 header = static_cast<u16>(((e.port << 8) & kHeaderPortMask) | ((len / 2) & kHeaderLengthMask) |
                                                    (seq ? kHeaderSeqFlag : 0));
                if (first) wm_header = header;
                else { out.push_back(static_cast<u8>(header)); out.push_back(static_cast<u8>(header >> 8)); }
                first = false;
                const std::size_t at = out.size();
                out.resize(at + len);
                read_bytes(e.data, out.data() + at, e.size);
                if (seq) {
                    if (e.seq[to_aid] == kNoSeq) e.seq[to_aid] = static_cast<u16>(send_seq_[to_aid][e.port & 7]++ & 0x7fff);
                    out.push_back(static_cast<u8>(e.seq[to_aid]));
                    out.push_back(static_cast<u8>(e.seq[to_aid] >> 8));
                } else {
                    e.sending = static_cast<u16>(e.sending | bit);
                }
                e.last_sent[to_aid] = cycle;
            }
        }
        if (my_aid() == 0) wm_header |= kHeaderVsync;
        return out;
    }

    // Reports every entry that has reached all its destinations.
    void reap() {
        for (auto& q : queue_)
            for (auto it = q.begin(); it != q.end();) {
                if (it->rest == 0) {
                    port_send_callback(*it, kSuccess);
                    it = q.erase(it);
                } else {
                    ++it;
                }
            }
    }

    // Non-sequential packets get no retry (as with MP's default retry count):
    // once out, they count as sent.
    void settle_unsequenced(u16 received) {
        for (auto& q : queue_)
            for (SendEntry& e : q) {
                if (!e.sending) continue;
                e.sent = static_cast<u16>(e.sent | (e.sending & received));
                e.rest = static_cast<u16>(e.rest & ~e.sending);
                e.sending = 0;
            }
    }

    // `acks` = the newest in-order sequence number `from_aid` has taken, per port.
    void apply_acks(u16 from_aid, const std::array<u16, 8>& acks) {
        const u16 bit = static_cast<u16>(1u << from_aid);
        for (auto& q : queue_)
            for (SendEntry& e : q) {
                const u16 seq = e.seq[from_aid];
                if (!(e.port & kSeqPortFlag) || !(e.rest & bit) || seq == kNoSeq) continue;
                const u16 acked = acks[e.port & 7];
                if (acked != kNoSeq && seq_reached(acked, seq)) {
                    e.rest = static_cast<u16>(e.rest & ~bit);
                    e.sent = static_cast<u16>(e.sent | bit);
                }
            }
    }
    static void write_acks(Writer& w, const std::array<u16, 8>& acks) { for (u16 a : acks) w.u16_(a); }
    static std::array<u16, 8> read_acks(Reader& rd) {
        std::array<u16, 8> a{};
        for (u16& v : a) v = rd.u16_();
        return a;
    }

    // WMSP_ParsePortPacket. Sequential packets are taken strictly in order (a gap
    // means one was lost: it and what follows come again).
    void parse_ports(u16 src_aid, u16 wm_header, u32 data, u16 length, u32 recv_buf, std::array<u16, 8>& seqs) {
        int rest = length;
        bool first = true;
        u32 p = data;
        const bool parent = my_aid() == 0;
        while (rest > 0) {
            u16 header;
            if (first) { header = wm_header; first = false; }
            else { header = r16(p); p += 2; rest -= 2; }
            u32 len = (header & kHeaderLengthMask) * 2u;
            if (len == 0) len = 0x200;
            const bool dest_flag = (header & kHeaderDestBitmap) != 0;
            const bool seq_flag = (header & kHeaderSeqFlag) != 0;
            const u32 packet = len + (seq_flag ? 2 : 0) + (dest_flag ? 2 : 0);
            rest -= static_cast<int>(packet);
            if (rest < 0) break;
            const u16 port = static_cast<u16>((header & kHeaderPortMask) >> 8);
            const u32 contents = p;
            u32 footer = p + len;
            p += packet;
            u32 seq_no = 0xffff;
            if (seq_flag) {
                u16& cur = seqs[port & 7];
                const u16 got = static_cast<u16>(r16(footer) & 0x7fff);
                footer += 2;
                if (cur != kNoSeq && got != ((cur + 1u) & 0x7fffu)) continue;  // duplicate or gap
                cur = got;
                seq_no = got;
            }
            if (dest_flag && !(r16(footer) & (1u << my_aid()))) continue;
            Record r = record(kPortRecv, kSuccess);
            r.put16(L::PortRecvCallback::state, kCodePortRecv);
            r.put16(L::PortRecvCallback::port, port);
            r.put32(L::PortRecvCallback::recvBuf, recv_buf);
            r.put32(L::PortRecvCallback::data, contents);
            r.put16(L::PortRecvCallback::length, static_cast<u16>(len));
            r.put16(L::PortRecvCallback::aid, src_aid);
            r.put16(L::PortRecvCallback::myAid, my_aid());
            r.put16(L::PortRecvCallback::seqNo, static_cast<u16>(seq_no));
            r.put16(L::PortRecvCallback::maxSendDataSize, st16(parent ? L::Status::mp_parentSize : L::Status::mp_childSize));
            r.put16(L::PortRecvCallback::maxRecvDataSize, st16(parent ? L::Status::mp_childSize : L::Status::mp_parentSize));
            post(r);
        }
    }

    u32 next_recv_buf() {
        const u16 sel = static_cast<u16>(st16(L::Status::mp_recvBufSel) ^ 1);
        st16(L::Status::mp_recvBufSel, sel);
        return r32(status_ + L::Status::mp_recvBuf + 4u * sel);
    }

    // Parent: once per frame, close the previous exchange and poll the children.
    void parent_cycle() {
        if (cycle_open_) finish_parent_cycle();
        const u16 polled = static_cast<u16>(child_bitmap() & 0xfffe);
        if (!polled) return;
        ++cycle_;
        for (u16 aid = 1; aid < 16; ++aid) {
            ChildLink& c = children_[aid];
            if (!c.used) continue;
            c.replied = false;
            c.reply.clear();
            u16 header = 0;
            const std::vector<u8> frame = make_frame(aid, header, cycle_);
            Writer w = header_msg(kMsgMp);
            w.u32_(session_);
            w.u32_(cycle_);
            w.u16_(aid);
            w.u16_(polled);
            write_acks(w, c.recv_seq);
            w.u16_(header);
            w.u16_(static_cast<u16>(frame.size()));
            w.bytes(frame.data(), frame.size());
            c.poll = w.b;
            udp_.send_to(c.addr, w.b);
        }
        polled_ = polled;
        cycle_open_ = true;
    }

    void on_reply(const Mac& from, Reader& rd) {
        const u32 session = rd.u32_();
        const u32 cycle = rd.u32_();
        const u16 aid = rd.u16_();
        const std::array<u16, 8> acks = read_acks(rd);
        const u16 header = rd.u16_();
        const u16 len = rd.u16_();
        const u8* data = rd.view(len);
        if (!rd.ok || session != session_ || aid < 1 || aid > 15 || state() != kMpParent) return;
        ChildLink& c = children_[aid];
        if (!c.used || c.mac != from) return;
        c.heard = line_;
        apply_acks(aid, acks);
        reap();
        if (!cycle_open_ || cycle != cycle_ || c.replied) return;
        c.replied = true;
        parent_misses_ = 0;
        c.reply_header = header;
        c.reply.assign(data, data + len);
        bool all = true;
        for (u16 i = 1; i < 16; ++i)
            if ((polled_ & (1u << i)) && children_[i].used && !children_[i].replied) all = false;
        if (all && callbacks_.empty()) finish_parent_cycle();
    }

    // WmspIndicateMaMultiPollEnd
    void finish_parent_cycle() {
        cycle_open_ = false;
        const u32 buf = next_recv_buf();
        const u16 buf_size = st16(L::Status::mp_recvBufSize);
        const u16 stride = static_cast<u16>((12u + st16(L::Status::mp_maxRecvSize) + 1u) & ~1u);
        const u32 head = L::MpRecvHeader::data;
        u16 count = 0, missing = 0, received = 0;
        for (u16 aid = 1; aid < 16; ++aid) {
            if (!(polled_ & (1u << aid))) continue;
            const u32 block = buf + head + static_cast<u32>(count) * stride;
            if (block + stride > buf + buf_size) break;
            ChildLink& c = children_[aid];
            const bool ok = c.used && c.replied;
            const u16 len = ok ? static_cast<u16>(std::min<std::size_t>(c.reply.size(), stride - 10u)) : 0;
            // The block length loses the header's 2 bytes before the callback, as in the SDK.
            w16(block + L::MpRecvData::length, len);
            w16(block + L::MpRecvData::rate_rssi, 0x0060);
            w16(block + L::MpRecvData::aid, aid);
            w16(block + L::MpRecvData::noResponse, ok ? 0 : 1);
            w16(block + L::MpRecvData::wmHeader, ok ? c.reply_header : 0);
            if (ok) {
                write_bytes(block + L::MpRecvData::cdata, c.reply.data(), len);
                received = static_cast<u16>(received | (1u << aid));
            } else {
                missing = static_cast<u16>(missing | (1u << aid));
            }
            ++count;
        }
        w16(buf + L::MpRecvHeader::bitmap, missing);
        w16(buf + L::MpRecvHeader::errBitmap, 0);
        w16(buf + L::MpRecvHeader::count, count);
        w16(buf + L::MpRecvHeader::length, stride);
        w16(buf + L::MpRecvHeader::txCount, 0);
        u16 index = 0;
        for (u16 aid = 1; aid < 16; ++aid) {
            if (!(polled_ & (1u << aid))) continue;
            const u32 block = buf + head + static_cast<u32>(index++) * stride;
            if (!(received & (1u << aid))) continue;
            st16(L::Status::mp_readyBitmap, static_cast<u16>(st16(L::Status::mp_readyBitmap) | (1u << aid)));
            const u16 len = r16(block + L::MpRecvData::length);
            if (len) parse_ports(aid, r16(block + L::MpRecvData::wmHeader), block + L::MpRecvData::cdata, len, buf,
                                 children_[aid].recv_seq);
        }
        settle_unsequenced(received);
        reap();
        Record r = record(kStartMp, kSuccess);
        r.put16(L::StartMPCallback::state, kMpEndInd);
        r.put32(L::StartMPCallback::recvBuf, buf);
        post(r);
    }

    // Child: WmspIndicateMaMultiPoll, then the reply.
    void on_mp(const Mac& from, Reader& rd) {
        const u32 session = rd.u32_();
        const u32 cycle = rd.u32_();
        const u16 aid = rd.u16_();
        const u16 polled = rd.u16_();
        const std::array<u16, 8> acks = read_acks(rd);
        const u16 header = rd.u16_();
        const u16 len = rd.u16_();
        const u8* data = rd.view(len);
        const u16 s = state();
        if (!rd.ok || (s != kChild && s != kMpChild) || from != parent_.mac || session != parent_.session ||
            aid != my_aid())
            return;
        parent_heard_ = line_;
        if (s != kMpChild) return;
        if (cycle == last_frame_cycle_ && !last_reply_.empty()) {
            udp_.send_to(parent_.addr, last_reply_);  // our reply went missing: the parent asks again
            return;
        }
        if (cycle < last_frame_cycle_) return;
        last_frame_cycle_ = cycle;
        apply_acks(0, acks);
        reap();
        const u32 buf = next_recv_buf();
        const u16 buf_size = st16(L::Status::mp_recvBufSize);
        const u16 room = buf_size > L::MpRecvBuf::data ? static_cast<u16>(buf_size - L::MpRecvBuf::data) : 0;
        const u16 n = std::min<u16>(len, room);
        u8 head[L::MpRecvBuf::data]{};
        auto put16 = [&](u32 off, u16 v) { head[off] = static_cast<u8>(v); head[off + 1] = static_cast<u8>(v >> 8); };
        put16(L::MpRecvBuf::length, n);
        put16(L::MpRecvBuf::rate_rssi, 0x0060);
        std::memcpy(head + L::MpRecvBuf::destAdrs, mac_.data(), 6);
        std::memcpy(head + L::MpRecvBuf::srcAdrs, parent_.mac.data(), 6);
        put16(L::MpRecvBuf::bitmap, polled);
        put16(L::MpRecvBuf::wmHeader, header);
        write_bytes(buf, head, sizeof head);
        write_bytes(buf + L::MpRecvBuf::data, data, n);
        Record r = record(kStartMp, kSuccess);
        r.put16(L::StartMPCallback::state, kMpInd);
        r.put32(L::StartMPCallback::recvBuf, buf);
        r.put(L::StartMPCallback::srcAdrs, parent_.mac.data(), 6);
        r.put(L::StartMPCallback::destAdrs, mac_.data(), 6);
        r.put16(L::StartMPCallback::pollbmp, polled);
        post(r);
        if (n) parse_ports(0, header, buf + L::MpRecvBuf::data, n, buf, parent_recv_seq_);
        // Reply with whatever the game has queued.
        u16 reply_header = 0;
        const std::vector<u8> reply = make_frame(0, reply_header, cycle);
        Writer w = header_msg(kMsgReply);
        w.u32_(parent_.session);
        w.u32_(cycle);
        w.u16_(my_aid());
        write_acks(w, parent_recv_seq_);
        w.u16_(reply_header);
        w.u16_(static_cast<u16>(reply.size()));
        w.bytes(reply.data(), reply.size());
        last_reply_ = w.b;
        udp_.send_to(parent_.addr, w.b);
        settle_unsequenced(1);
        reap();
        Record ack = record(kStartMp, kSuccess);
        ack.put16(L::StartMPCallback::state, kMpAckInd);
        post(ack);
    }

    void measure_channel(u32 req) {
        Record r = record(kMeasureChannel, state() == kIdle ? kSuccess : kIllegalState);
        r.put16(L::MeasureChannelCallback::channel, r16(req + 6));
        r.put16(L::MeasureChannelCallback::ccaBusyRatio, static_cast<u16>(rng_() % 8));
        post(r);
    }

    // ---- network ----
    Writer header(Msg type) { return header_msg(type); }
    Writer header_msg(Msg type) {
        Writer w;
        w.bytes(kMagic, 4);
        w.u8_(type);
        w.u8_(0);
        w.bytes(mac_.data(), 6);
        return w;
    }

    void poll_network() {
        u8 buf[2048];
        for (int i = 0; i < 64; ++i) {
            sockaddr_in from{};
            socklen_t len = sizeof from;
            const ssize_t n = ::recvfrom(udp_.fd, buf, sizeof buf, 0, reinterpret_cast<sockaddr*>(&from), &len);
            if (n <= 0) return;
            Reader rd{buf, static_cast<std::size_t>(n)};
            char magic[4];
            rd.bytes(magic, 4);
            const u8 type = rd.u8_();
            rd.u8_();
            Mac mac;
            rd.bytes(mac.data(), 6);
            if (!rd.ok || std::memcmp(magic, kMagic, 4) != 0 || mac == mac_ || !status_) continue;
            if (opt_.log && type != kMsgMp && type != kMsgReply) log("net: message %u from %02x:%02x", type, mac[4], mac[5]);
            switch (type) {
            case kMsgBeacon: on_beacon(mac, from, rd); break;
            case kMsgAssoc: on_assoc(mac, from, rd); break;
            case kMsgAssocOk: on_assoc_ok(mac, rd); break;
            case kMsgAssocNg: on_assoc_ng(mac, rd); break;
            case kMsgDeauth: on_deauth(mac, rd); break;
            case kMsgMp:
                note_poll(mac, rd);
                // A poll writes the next receive buffer: only once ARM9 has taken the
                // previous callbacks (two buffers alternate, as in the SDK).
                if (!callbacks_.empty()) { pending_mp_.assign(buf, buf + n); pending_from_ = mac; continue; }
                on_mp(mac, rd);
                break;
            case kMsgReply: on_reply(mac, rd); break;
            default: break;
            }
        }
    }

    // A child counts each new poll from its parent as it arrives (processed now or later).
    void note_poll(const Mac& from, Reader rd) {
        const u32 session = rd.u32_();
        const u32 cycle = rd.u32_();
        if (!rd.ok || state() != kMpChild || from != parent_.mac || session != parent_.session) return;
        if (cycle > seen_cycle_) {
            seen_cycle_ = cycle;
            child_misses_ = 0;
        }
    }

    void flush_pending_mp() {
        if (pending_mp_.empty() || !callbacks_.empty()) return;
        std::vector<u8> m;
        m.swap(pending_mp_);
        Reader rd{m.data(), m.size()};
        rd.i = 12;  // past the message header
        on_mp(pending_from_, rd);
    }

    struct Request {
        u32 addr;
        u64 due;
    };

    dsr::Machine& m_;
    Options opt_;
    Udp udp_;
    std::mt19937 rng_;
    Mac mac_{};
    u64 line_ = 0;
    std::deque<Request> requests_;
    std::deque<Record> callbacks_;
    u32 wm7buf_ = 0, status_ = 0, fifo7to9_ = 0;

    // parent
    u32 session_ = 0;
    u64 next_beacon_ = 0;
    std::array<ChildLink, 16> children_{};
    u32 cycle_ = 0;
    bool cycle_open_ = false;
    u16 polled_ = 0;
    int parent_misses_ = 0;
    int stall_frames_ = 0;
    long long stall_max_ms_ = 0;
    // child
    std::vector<KnownParent> parents_;
    KnownParent parent_;
    std::array<u8, 24> child_ssid_{};
    bool assoc_pending_ = false;
    u64 assoc_retry_ = 0, assoc_give_up_ = 0, parent_heard_ = 0;
    std::array<u16, 8> parent_recv_seq_{};
    u32 last_frame_cycle_ = 0;
    std::vector<u8> last_reply_;
    u32 seen_cycle_ = 0, waited_cycle_ = 0;
    int child_misses_ = 0;
    std::vector<u8> pending_mp_;
    Mac pending_from_{};
    // scan
    bool scan_pending_ = false, scan_ex_ = false;
    u64 scan_done_ = 0;
    u32 scan_buf_ = 0, scan_buf_size_ = 0, scan_round_ = 0;
    u16 scan_channel_ = 0, scan_channel_list_ = 0;
    // both
    std::array<std::deque<SendEntry>, 4> queue_;
    std::array<std::array<u16, 8>, 16> send_seq_{};
};

} // namespace

std::unique_ptr<Link> install(dsr::Machine& machine, const Options& options) {
    if (!options.enabled) return nullptr;
    auto service = std::make_unique<Service>(machine, options);
    if (!service->start()) {
        std::fprintf(stderr, "[wm] no UDP socket on port %u: wireless play stays off\n", options.port);
        return nullptr;
    }
    return service;
}

#endif

} // namespace wmlink
