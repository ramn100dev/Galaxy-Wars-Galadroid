// Native stand-in for the DS ARM7 wireless service (NitroSDK "WMSP") over UDP.
//
// DS games talk to the wireless hardware through NitroSDK's WM library: the ARM9
// half (game code, recompiled as is) sends requests to the ARM7 half over the IPC
// FIFO (PXI tag 10) and gets results back as callback records. The ARM7 half
// drives a radio this runtime does not emulate. This component replaces it: it
// takes the ARM9 requests, keeps the shared WMStatus block up to date and answers
// with the same records the SDK's ARM7 code would, while parents, children and
// their MP (multi-poll) data travel as UDP datagrams between two copies of the
// port on the same network (beacons are broadcast; data is unicast).
//
// MP timing is relaxed on purpose: a parent polls once per frame and a child
// answers as soon as the poll arrives, so network latency only delays data, it
// never breaks the protocol. Sequential ports (8-15) are retransmitted until the
// peer acknowledges them, like the real MP retry.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace dsr {
class Machine;
}

namespace wmlink {

struct Options {
    bool enabled = true;
    std::uint16_t port = 29610;          // UDP port, the same on every device
    std::vector<std::string> peers;      // extra unicast targets "ip" or "ip:port"
    bool broadcast = true;               // announce/scan on the local network
    bool log = false;                    // trace requests and callbacks to stderr
    unsigned loss_percent = 0;           // testing: drop this share of outgoing datagrams
    double delay_ms = 0;                 // testing: deliver outgoing datagrams this late
    double jitter_ms = 0;                // testing: plus a random extra delay of up to this much
};

class Link {
public:
    virtual ~Link() = default;
    // Short human-readable state ("parent, 1 child", "scanning"...), for overlays.
    virtual std::string status_line() const = 0;
    // True while this console is connected to another one's game (a DS "child").
    virtual bool joined() const = 0;
};

// Installs the service on `machine` (PXI hook + scanline hook). Returns null when
// disabled or when no UDP socket could be opened (the game then sees the same
// "wireless unavailable" it saw before).
std::unique_ptr<Link> install(dsr::Machine& machine, const Options& options);

// Parses --wm-* style settings: "port=N", "peer=HOST[:PORT]", "broadcast=0/1",
// "log=1", "loss=N", "delay=MS", "jitter=MS" (testing), "off". Unknown keys are ignored.
void apply_setting(Options& options, const std::string& key, const std::string& value);

} // namespace wmlink
