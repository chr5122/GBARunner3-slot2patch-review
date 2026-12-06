#pragma once

constexpr u32 kMailboxMagic = 0x31554652;
constexpr unsigned kQueueSize = 8;
constexpr unsigned kWords = 24;

enum MessageType : u32 { Advertisement = 1, Join, Joined, Payload, Leave };

enum OnlineStage : u32 {
    ONL_OFF = 0,
    ONL_SCAN = 1,
    ONL_AUTH = 2,
    ONL_ASSOC = 3,
    ONL_DHCP_DISC = 4,
    ONL_DHCP_REQ = 5,
    ONL_ARP = 6,
    ONL_HANDSHAKE = 7,
    ONL_READY = 8,
};

struct alignas(32) OnlineConfig {
    u32 enabled;
    u32 serverIp;     // IPv4 in network byte order
    u32 roomId;
    u16 serverPort;   // host byte order
    u16 ssidLen;
    char ssid[32];
    volatile u32 stage;
    volatile u32 myIp;
    volatile u32 peers;
    volatile u32 rxCount;
};
static_assert(sizeof(OnlineConfig) == 64);

struct Message {
    u32 type, sender, recipient, length;
    u32 words[kWords];
};
struct alignas(32) Index {
    volatile u32 value;
};
struct alignas(32) Mailbox {
    u32 magic;
    volatile u32 endpoint;
    volatile u32 radioStage;
    volatile u32 initCode, rfPinsStatus, powerClock;
    volatile u32 extKeys;
    Index outHead, outTail, inHead, inTail;
    Message out[kQueueSize], in[kQueueSize];
    OnlineConfig online;
};
static_assert(offsetof(Mailbox, out) == 160 && sizeof(Message) == 112);
