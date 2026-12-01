// Generated from NitroSDK 4.2 nitro/wm/common/wm.h (ARM EABI layout); the ARM9 WM
// library in Geometry Wars: Galaxies (NitroSDK 4.0) uses the same layout (checked
// against its WmInitCore / WmReceiveFifo). Offsets of top-level fields, in bytes.
#pragma once
#include <cstdint>

namespace wmlink::layout {
namespace MpRecvData {
constexpr std::uint32_t length = 0x0;
constexpr std::uint32_t rate_rssi = 0x2;
constexpr std::uint32_t aid = 0x4;
constexpr std::uint32_t noResponse = 0x6;
constexpr std::uint32_t wmHeader = 0x8;
constexpr std::uint32_t cdata = 0xa;
constexpr std::uint32_t kSize = 0xc;
}
namespace ParentParam {
constexpr std::uint32_t userGameInfo = 0x0;
constexpr std::uint32_t userGameInfoLength = 0x4;
constexpr std::uint32_t padding = 0x6;
constexpr std::uint32_t ggid = 0x8;
constexpr std::uint32_t tgid = 0xc;
constexpr std::uint32_t entryFlag = 0xe;
constexpr std::uint32_t maxEntry = 0x10;
constexpr std::uint32_t multiBootFlag = 0x12;
constexpr std::uint32_t KS_Flag = 0x14;
constexpr std::uint32_t CS_Flag = 0x16;
constexpr std::uint32_t beaconPeriod = 0x18;
constexpr std::uint32_t rsv1 = 0x1a;
constexpr std::uint32_t rsv2 = 0x22;
constexpr std::uint32_t channel = 0x32;
constexpr std::uint32_t parentMaxSize = 0x34;
constexpr std::uint32_t childMaxSize = 0x36;
constexpr std::uint32_t rsv = 0x38;
constexpr std::uint32_t kSize = 0x40;
}
namespace Status {
constexpr std::uint32_t state = 0x0;
constexpr std::uint32_t BusyApiid = 0x2;
constexpr std::uint32_t apiBusy = 0x4;
constexpr std::uint32_t scan_continue = 0x8;
constexpr std::uint32_t mp_flag = 0xc;
constexpr std::uint32_t dcf_flag = 0x10;
constexpr std::uint32_t ks_flag = 0x14;
constexpr std::uint32_t dcf_sendFlag = 0x18;
constexpr std::uint32_t VSyncFlag = 0x1c;
constexpr std::uint32_t wlVersion = 0x20;
constexpr std::uint32_t macVersion = 0x28;
constexpr std::uint32_t rfVersion = 0x2a;
constexpr std::uint32_t bbpVersion = 0x2c;
constexpr std::uint32_t mp_parentSize = 0x30;
constexpr std::uint32_t mp_childSize = 0x32;
constexpr std::uint32_t mp_parentMaxSize = 0x34;
constexpr std::uint32_t mp_childMaxSize = 0x36;
constexpr std::uint32_t mp_sendSize = 0x38;
constexpr std::uint32_t mp_recvSize = 0x3a;
constexpr std::uint32_t mp_maxSendSize = 0x3c;
constexpr std::uint32_t mp_maxRecvSize = 0x3e;
constexpr std::uint32_t mp_parentVCount = 0x40;
constexpr std::uint32_t mp_childVCount = 0x42;
constexpr std::uint32_t mp_parentInterval = 0x44;
constexpr std::uint32_t mp_childInterval = 0x46;
constexpr std::uint32_t mp_parentIntervalTick = 0x48;
constexpr std::uint32_t mp_childIntervalTick = 0x50;
constexpr std::uint32_t mp_minFreq = 0x58;
constexpr std::uint32_t mp_freq = 0x5a;
constexpr std::uint32_t mp_maxFreq = 0x5c;
constexpr std::uint32_t mp_vsyncOrderedFlag = 0x5e;
constexpr std::uint32_t mp_vsyncFlag = 0x60;
constexpr std::uint32_t mp_count = 0x62;
constexpr std::uint32_t mp_limitCount = 0x64;
constexpr std::uint32_t mp_resumeFlag = 0x66;
constexpr std::uint32_t mp_prevPollBitmap = 0x68;
constexpr std::uint32_t mp_prevWmHeader = 0x6a;
constexpr std::uint32_t mp_prevTxop = 0x6c;
constexpr std::uint32_t mp_prevDataLength = 0x6e;
constexpr std::uint32_t mp_recvBufSel = 0x70;
constexpr std::uint32_t mp_recvBufSize = 0x72;
constexpr std::uint32_t mp_recvBuf = 0x74;
constexpr std::uint32_t mp_sendBuf = 0x7c;
constexpr std::uint32_t mp_sendBufSize = 0x80;
constexpr std::uint32_t mp_ackTime = 0x82;
constexpr std::uint32_t mp_waitAckFlag = 0x84;
constexpr std::uint32_t mp_readyBitmap = 0x86;
constexpr std::uint32_t mp_newFrameFlag = 0x88;
constexpr std::uint32_t mp_setDataFlag = 0x8a;
constexpr std::uint32_t mp_sentDataFlag = 0x8c;
constexpr std::uint32_t mp_bufferEmptyFlag = 0x8e;
constexpr std::uint32_t mp_isPolledFlag = 0x90;
constexpr std::uint32_t mp_minPollBmpMode = 0x92;
constexpr std::uint32_t mp_singlePacketMode = 0x94;
constexpr std::uint32_t reserved_c = 0x96;
constexpr std::uint32_t mp_defaultRetryCount = 0x98;
constexpr std::uint32_t mp_ignoreFatalErrorMode = 0x9a;
constexpr std::uint32_t mp_ignoreSizePrecheckMode = 0x9c;
constexpr std::uint32_t mp_pingFlag = 0x9e;
constexpr std::uint32_t mp_pingCounter = 0xa0;
constexpr std::uint32_t dcf_destAdr = 0xa2;
constexpr std::uint32_t dcf_sendData = 0xa8;
constexpr std::uint32_t dcf_sendSize = 0xac;
constexpr std::uint32_t dcf_recvBufSel = 0xae;
constexpr std::uint32_t dcf_recvBuf = 0xb0;
constexpr std::uint32_t dcf_recvBufSize = 0xb8;
constexpr std::uint32_t curr_tgid = 0xba;
constexpr std::uint32_t linkLevel = 0xbc;
constexpr std::uint32_t minRssi = 0xbe;
constexpr std::uint32_t rssiCounter = 0xc0;
constexpr std::uint32_t beaconIndicateFlag = 0xc2;
constexpr std::uint32_t wepKeyId = 0xc4;
constexpr std::uint32_t pwrMgtMode = 0xc6;
constexpr std::uint32_t miscFlags = 0xc8;
constexpr std::uint32_t VSyncBitmap = 0xcc;
constexpr std::uint32_t valarm_queuedFlag = 0xce;
constexpr std::uint32_t v_tsf = 0xd0;
constexpr std::uint32_t v_tsf_bak = 0xd4;
constexpr std::uint32_t v_remain = 0xd8;
constexpr std::uint32_t valarm_counter = 0xdc;
constexpr std::uint32_t reserved_e = 0xde;
constexpr std::uint32_t MacAddress = 0xe0;
constexpr std::uint32_t mode = 0xe6;
constexpr std::uint32_t pparam = 0xe8;
constexpr std::uint32_t childMacAddress = 0x128;
constexpr std::uint32_t child_bitmap = 0x182;
constexpr std::uint32_t pInfoBuf = 0x184;
constexpr std::uint32_t aid = 0x188;
constexpr std::uint32_t parentMacAddress = 0x18a;
constexpr std::uint32_t scan_channel = 0x190;
constexpr std::uint32_t reserved_f = 0x192;
constexpr std::uint32_t wepMode = 0x196;
constexpr std::uint32_t wep_flag = 0x198;
constexpr std::uint32_t wepKey = 0x19c;
constexpr std::uint32_t rate = 0x1ec;
constexpr std::uint32_t preamble = 0x1ee;
constexpr std::uint32_t tmptt = 0x1f0;
constexpr std::uint32_t retryLimit = 0x1f2;
constexpr std::uint32_t enableChannel = 0x1f4;
constexpr std::uint32_t allowedChannel = 0x1f6;
constexpr std::uint32_t portSeqNo = 0x1f8;
constexpr std::uint32_t sendQueueData = 0x2f8;
constexpr std::uint32_t sendQueueFreeList = 0x6f8;
constexpr std::uint32_t sendQueue = 0x6fc;
constexpr std::uint32_t readyQueue = 0x70c;
constexpr std::uint32_t sendQueueMutex = 0x71c;
constexpr std::uint32_t sendQueueInUse = 0x734;
constexpr std::uint32_t mp_lastRecvTick = 0x738;
constexpr std::uint32_t mp_lifeTimeTick = 0x7b8;
constexpr std::uint32_t mp_current_minFreq = 0x7c0;
constexpr std::uint32_t mp_current_freq = 0x7c2;
constexpr std::uint32_t mp_current_maxFreq = 0x7c4;
constexpr std::uint32_t mp_current_minPollBmpMode = 0x7c6;
constexpr std::uint32_t mp_current_singlePacketMode = 0x7c8;
constexpr std::uint32_t mp_current_defaultRetryCount = 0x7ca;
constexpr std::uint32_t mp_current_ignoreFatalErrorMode = 0x7cc;
constexpr std::uint32_t reserved = 0x7ce;
constexpr std::uint32_t kSize = 0x7d0;
}
namespace GameInfo {
constexpr std::uint32_t magicNumber = 0x0;
constexpr std::uint32_t ver = 0x2;
constexpr std::uint32_t platform = 0x3;
constexpr std::uint32_t ggid = 0x4;
constexpr std::uint32_t tgid = 0x8;
constexpr std::uint32_t userGameInfoLength = 0xa;
constexpr std::uint32_t parentMaxSize = 0xc;
constexpr std::uint32_t childMaxSize = 0xe;
constexpr std::uint32_t kSize = 0x80;
}
namespace BssDesc {
constexpr std::uint32_t length = 0x0;
constexpr std::uint32_t rssi = 0x2;
constexpr std::uint32_t bssid = 0x4;
constexpr std::uint32_t ssidLength = 0xa;
constexpr std::uint32_t ssid = 0xc;
constexpr std::uint32_t capaInfo = 0x2c;
constexpr std::uint32_t rateSet = 0x2e;
constexpr std::uint32_t beaconPeriod = 0x32;
constexpr std::uint32_t dtimPeriod = 0x34;
constexpr std::uint32_t channel = 0x36;
constexpr std::uint32_t cfpPeriod = 0x38;
constexpr std::uint32_t cfpMaxDuration = 0x3a;
constexpr std::uint32_t gameInfoLength = 0x3c;
constexpr std::uint32_t otherElementCount = 0x3e;
constexpr std::uint32_t gameInfo = 0x40;
constexpr std::uint32_t kSize = 0xc0;
}
namespace Arm7Buf {
constexpr std::uint32_t status = 0x0;
constexpr std::uint32_t reserved_a = 0x4;
constexpr std::uint32_t fifo7to9 = 0x8;
constexpr std::uint32_t reserved_b = 0xc;
constexpr std::uint32_t connectPInfo = 0x10;
constexpr std::uint32_t requestBuf = 0xd0;
constexpr std::uint32_t kSize = 0x2d0;
}
namespace Arm9Buf {
constexpr std::uint32_t WM7 = 0x0;
constexpr std::uint32_t status = 0x4;
constexpr std::uint32_t indbuf = 0x8;
constexpr std::uint32_t fifo9to7 = 0xc;
constexpr std::uint32_t fifo7to9 = 0x10;
constexpr std::uint32_t dmaNo = 0x14;
constexpr std::uint32_t scanOnlyFlag = 0x16;
constexpr std::uint32_t CallbackTable = 0x18;
constexpr std::uint32_t indCallback = 0xc8;
constexpr std::uint32_t portCallbackTable = 0xcc;
constexpr std::uint32_t portCallbackArgument = 0x10c;
constexpr std::uint32_t connectedAidBitmap = 0x14c;
constexpr std::uint32_t myAid = 0x150;
constexpr std::uint32_t reserved1 = 0x152;
constexpr std::uint32_t kSize = 0x200;
}
namespace MPParam {
constexpr std::uint32_t mask = 0x0;
constexpr std::uint32_t minFrequency = 0x4;
constexpr std::uint32_t frequency = 0x6;
constexpr std::uint32_t maxFrequency = 0x8;
constexpr std::uint32_t parentSize = 0xa;
constexpr std::uint32_t childSize = 0xc;
constexpr std::uint32_t parentInterval = 0xe;
constexpr std::uint32_t childInterval = 0x10;
constexpr std::uint32_t parentVCount = 0x12;
constexpr std::uint32_t childVCount = 0x14;
constexpr std::uint32_t defaultRetryCount = 0x16;
constexpr std::uint32_t minPollBmpMode = 0x18;
constexpr std::uint32_t singlePacketMode = 0x19;
constexpr std::uint32_t ignoreFatalErrorMode = 0x1a;
constexpr std::uint32_t ignoreSizePrecheckMode = 0x1b;
constexpr std::uint32_t kSize = 0x1c;
}
namespace StartMPReq {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t rsv1 = 0x2;
constexpr std::uint32_t recvBuf = 0x4;
constexpr std::uint32_t recvBufSize = 0x8;
constexpr std::uint32_t sendBuf = 0xc;
constexpr std::uint32_t sendBufSize = 0x10;
constexpr std::uint32_t param = 0x14;
constexpr std::uint32_t tmpParam = 0x30;
constexpr std::uint32_t kSize = 0x40;
}
namespace StartConnectReq {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t reserved = 0x2;
constexpr std::uint32_t pInfo = 0x4;
constexpr std::uint32_t ssid = 0x8;
constexpr std::uint32_t powerSave = 0x20;
constexpr std::uint32_t reserved2 = 0x24;
constexpr std::uint32_t authMode = 0x26;
constexpr std::uint32_t kSize = 0x28;
}
namespace StartScanReq {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t channel = 0x2;
constexpr std::uint32_t scanBuf = 0x4;
constexpr std::uint32_t maxChannelTime = 0x8;
constexpr std::uint32_t bssid = 0xa;
constexpr std::uint32_t kSize = 0x10;
}
namespace StartScanExReq {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t channelList = 0x2;
constexpr std::uint32_t scanBuf = 0x4;
constexpr std::uint32_t scanBufSize = 0x8;
constexpr std::uint32_t maxChannelTime = 0xa;
constexpr std::uint32_t bssid = 0xc;
constexpr std::uint32_t scanType = 0x12;
constexpr std::uint32_t ssidLength = 0x14;
constexpr std::uint32_t ssid = 0x16;
constexpr std::uint32_t ssidMatchLength = 0x36;
constexpr std::uint32_t rsv = 0x38;
constexpr std::uint32_t kSize = 0x3c;
}
namespace PortSendCallback {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t errcode = 0x2;
constexpr std::uint32_t wlCmdID = 0x4;
constexpr std::uint32_t wlResult = 0x6;
constexpr std::uint32_t state = 0x8;
constexpr std::uint32_t port = 0xa;
constexpr std::uint32_t destBitmap = 0xc;
constexpr std::uint32_t restBitmap = 0xe;
constexpr std::uint32_t sentBitmap = 0x10;
constexpr std::uint32_t rsv = 0x12;
constexpr std::uint32_t data = 0x14;
constexpr std::uint32_t seqNo = 0x1a;
constexpr std::uint32_t callback = 0x1c;
constexpr std::uint32_t arg = 0x20;
constexpr std::uint32_t maxSendDataSize = 0x24;
constexpr std::uint32_t maxRecvDataSize = 0x26;
constexpr std::uint32_t kSize = 0x28;
}
namespace PortRecvCallback {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t errcode = 0x2;
constexpr std::uint32_t state = 0x4;
constexpr std::uint32_t port = 0x6;
constexpr std::uint32_t recvBuf = 0x8;
constexpr std::uint32_t data = 0xc;
constexpr std::uint32_t length = 0x10;
constexpr std::uint32_t aid = 0x12;
constexpr std::uint32_t macAddress = 0x14;
constexpr std::uint32_t seqNo = 0x1a;
constexpr std::uint32_t arg = 0x1c;
constexpr std::uint32_t myAid = 0x20;
constexpr std::uint32_t connectedAidBitmap = 0x22;
constexpr std::uint32_t ssid = 0x24;
constexpr std::uint32_t reason = 0x3c;
constexpr std::uint32_t rsv = 0x3e;
constexpr std::uint32_t maxSendDataSize = 0x40;
constexpr std::uint32_t maxRecvDataSize = 0x42;
constexpr std::uint32_t kSize = 0x44;
}
namespace StartParentCallback {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t errcode = 0x2;
constexpr std::uint32_t wlCmdID = 0x4;
constexpr std::uint32_t wlResult = 0x6;
constexpr std::uint32_t state = 0x8;
constexpr std::uint32_t macAddress = 0xa;
constexpr std::uint32_t aid = 0x10;
constexpr std::uint32_t reason = 0x12;
constexpr std::uint32_t ssid = 0x14;
constexpr std::uint32_t parentSize = 0x2c;
constexpr std::uint32_t childSize = 0x2e;
constexpr std::uint32_t kSize = 0x30;
}
namespace StartConnectCallback {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t errcode = 0x2;
constexpr std::uint32_t wlCmdID = 0x4;
constexpr std::uint32_t wlResult = 0x6;
constexpr std::uint32_t state = 0x8;
constexpr std::uint32_t aid = 0xa;
constexpr std::uint32_t reason = 0xc;
constexpr std::uint32_t wlStatus = 0xe;
constexpr std::uint32_t macAddress = 0x10;
constexpr std::uint32_t parentSize = 0x16;
constexpr std::uint32_t childSize = 0x18;
constexpr std::uint32_t kSize = 0x1a;
}
namespace StartScanCallback {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t errcode = 0x2;
constexpr std::uint32_t wlCmdID = 0x4;
constexpr std::uint32_t wlResult = 0x6;
constexpr std::uint32_t state = 0x8;
constexpr std::uint32_t macAddress = 0xa;
constexpr std::uint32_t channel = 0x10;
constexpr std::uint32_t linkLevel = 0x12;
constexpr std::uint32_t ssidLength = 0x14;
constexpr std::uint32_t ssid = 0x16;
constexpr std::uint32_t gameInfoLength = 0x36;
constexpr std::uint32_t gameInfo = 0x38;
constexpr std::uint32_t kSize = 0xb8;
}
namespace StartScanExCallback {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t errcode = 0x2;
constexpr std::uint32_t wlCmdID = 0x4;
constexpr std::uint32_t wlResult = 0x6;
constexpr std::uint32_t state = 0x8;
constexpr std::uint32_t channelList = 0xa;
constexpr std::uint32_t reserved = 0xc;
constexpr std::uint32_t bssDescCount = 0xe;
constexpr std::uint32_t bssDesc = 0x10;
constexpr std::uint32_t linkLevel = 0x50;
constexpr std::uint32_t kSize = 0x70;
}
namespace StartMPCallback {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t errcode = 0x2;
constexpr std::uint32_t state = 0x4;
constexpr std::uint32_t reserved = 0x6;
constexpr std::uint32_t recvBuf = 0x8;
constexpr std::uint32_t timeStamp = 0xc;
constexpr std::uint32_t rate_rssi = 0xe;
constexpr std::uint32_t destAdrs = 0x10;
constexpr std::uint32_t srcAdrs = 0x16;
constexpr std::uint32_t seqNum = 0x1c;
constexpr std::uint32_t tmptt = 0x1e;
constexpr std::uint32_t pollbmp = 0x20;
constexpr std::uint32_t reserved2 = 0x22;
constexpr std::uint32_t kSize = 0x24;
}
namespace DisconnectCallback {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t errcode = 0x2;
constexpr std::uint32_t wlCmdID = 0x4;
constexpr std::uint32_t wlResult = 0x6;
constexpr std::uint32_t tryBitmap = 0x8;
constexpr std::uint32_t disconnectedBitmap = 0xa;
constexpr std::uint32_t kSize = 0xc;
}
namespace MpRecvHeader {
constexpr std::uint32_t bitmap = 0x0;
constexpr std::uint32_t errBitmap = 0x2;
constexpr std::uint32_t count = 0x4;
constexpr std::uint32_t length = 0x6;
constexpr std::uint32_t txCount = 0x8;
constexpr std::uint32_t data = 0xa;
constexpr std::uint32_t kSize = 0x16;
}
namespace MpRecvBuf {
constexpr std::uint32_t rsv1 = 0x0;
constexpr std::uint32_t length = 0x6;
constexpr std::uint32_t rsv2 = 0x8;
constexpr std::uint32_t ackTimeStamp = 0xa;
constexpr std::uint32_t timeStamp = 0xc;
constexpr std::uint32_t rate_rssi = 0xe;
constexpr std::uint32_t rsv3 = 0x10;
constexpr std::uint32_t rsv4 = 0x14;
constexpr std::uint32_t destAdrs = 0x18;
constexpr std::uint32_t srcAdrs = 0x1e;
constexpr std::uint32_t rsv5 = 0x24;
constexpr std::uint32_t seqCtrl = 0x2a;
constexpr std::uint32_t txop = 0x2c;
constexpr std::uint32_t bitmap = 0x2e;
constexpr std::uint32_t wmHeader = 0x30;
constexpr std::uint32_t data = 0x32;
constexpr std::uint32_t kSize = 0x36;
}
namespace IndCallback {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t errcode = 0x2;
constexpr std::uint32_t state = 0x4;
constexpr std::uint32_t reason = 0x6;
constexpr std::uint32_t kSize = 0x8;
}
namespace MeasureChannelCallback {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t errcode = 0x2;
constexpr std::uint32_t wlCmdID = 0x4;
constexpr std::uint32_t wlResult = 0x6;
constexpr std::uint32_t channel = 0x8;
constexpr std::uint32_t ccaBusyRatio = 0xa;
constexpr std::uint32_t kSize = 0xc;
}
namespace SetMPParameterCallback {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t errcode = 0x2;
constexpr std::uint32_t mask = 0x4;
constexpr std::uint32_t oldParam = 0x8;
constexpr std::uint32_t kSize = 0x24;
}
namespace BeaconRecvIndCallback {
constexpr std::uint32_t apiid = 0x0;
constexpr std::uint32_t errcode = 0x2;
constexpr std::uint32_t state = 0x4;
constexpr std::uint32_t tgid = 0x6;
constexpr std::uint32_t wmstate = 0x8;
constexpr std::uint32_t gameInfoLength = 0xa;
constexpr std::uint32_t gameInfo = 0xc;
constexpr std::uint32_t kSize = 0x8c;
}
} // namespace wmlink::layout
