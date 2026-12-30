/*
  L88Desc.h

  Descriptions of a Link S88 (Märklin L88, 60883), read on the CAN bus with
  the command 0x1D "Statusdaten Konfiguration" (CS2 CAN protocol 2.0, 3.3):

    request:  0x1D, UID of the L88 (4 bytes), index (1 byte)
    answer:   packets of 8 bytes (0x1D R, the hash field holds the packet
              number 0x0301, 0x0302...), then an end frame (0x1D R, hash of
              the L88): UID, index, number of packets.

  Index 0: number of measurement channels, number of settings, 2 free
  bytes, serial number (4 bytes), article ("60883", 8 bytes), name.
  Index 1..n: one setting each: channel number, type, then
    type 1 (list):   number of choices, current choice, 4 free bytes,
                     name, then the name of each choice;
    type 2 (slider): low, high, current value (16 bits each), name, text
                     of the low end, text of the high end, unit.
  Texts end with 0, in UTF-8 ("Länge Bus 1 (RJ45-1)", "µs").

  What the L88 does just after being powered (bench, 1 December 2026, with
  Railuino): it answers the ping at once, but sends its descriptions up to
  3 s late, once per request repeated, so that answers to older requests
  arrive in the middle of newer ones; and once a byte of a packet came
  shifted ("Länge BJus 2 (R45-2)"), once a bus length 0. So the reader:
    - puts each packet at its place, by its number;
    - keeps a description only if all its packets arrived, and drops the
      packets of an answer to another index at its end frame;
    - reads each description twice and keeps it only when both copies are
      identical (verify);
  and the caller waits SETTLE_MS after the first answer of the L88.

  Pure C++, no ESP32 dependency: tested on a PC (pio test -e native).
*/

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace L88Desc
{
    static const uint8_t CMD_STATUS_DATA = 0x1D;
    static const uint8_t MAX_CHANNELS = 16;
    static const uint8_t MAX_CHOICES = 4;
    static const uint16_t MAX_BYTES = 256; // 32 packets (7 at most on firmware 1.0)
    static const uint8_t MAX_PACKETS = MAX_BYTES / 8;

    struct Info
    {
        uint8_t measures = 0;  // measurement channels (none on the L88)
        uint8_t settings = 0;  // settings (12 on firmware 1.0)
        uint32_t serial = 0;
        char article[9] = {0}; // "60883"
        char name[24] = {0};   // "Link S88"
    };

    struct Channel
    {
        uint8_t number = 0;    // channel number (for the system command 0x0B)
        uint8_t type = 0;      // 1 list, 2 slider
        uint16_t low = 0;      // list: 0
        uint16_t high = 0;     // list: number of choices - 1
        uint16_t value = 0;    // list: index of the choice
        uint8_t choices = 0;   // list
        char label[40] = {0};
        char unit[8] = {0};    // slider
        char choice[MAX_CHOICES][24] = {};
    };

    // Decoders of an assembled description (false: too short, unknown type)
    bool decodeInfo(const uint8_t *data, uint16_t size, Info &out);
    bool decodeChannel(const uint8_t *data, uint16_t size, Channel &out);

    // FNV-1a, to compare two copies of a description
    uint32_t checksum(const uint8_t *data, uint16_t size);

    // Reads all the descriptions of one L88, without blocking. The caller
    // sends the requests (ask) and passes every 0x1D answer (onFrame).
    class Reader
    {
    public:
        typedef void (*AskFn)(uint32_t uid, uint8_t index, void *context);

        static const uint16_t ANSWER_MS = 500; // answer to a request
        static const uint8_t TRIES = 3;        // requests without a complete answer
        static const uint8_t VERIFY_TRIES = 4; // complete copies that did not match

        Reader(AskFn ask, void *context) : mAsk(ask), mContext(context) {}

        // Reads every description again, from index 0
        void start(uint32_t uid, uint32_t now);
        void stop() { mState = IDLE; }
        void setVerify(bool on) { mVerify = on; }

        // A frame 0x1D with the response bit: hash field, length, data
        void onFrame(uint16_t hash, uint8_t len, const uint8_t *data, uint32_t now);
        // Timeouts
        void poll(uint32_t now);

        bool reading() const { return mState == READING; }
        bool done() const { return mState == DONE; }
        bool failed() const { return mState == FAILED; }
        const Info &info() const { return mInfo; }
        uint8_t channelCount() const { return mCount; }
        const Channel &channel(uint8_t i) const { return mChannels[i]; }
        Channel *findChannel(uint8_t number);
        // Index being read (progress), number of descriptions (0: unknown)
        uint8_t index() const { return mIndex; }
        uint8_t descriptions() const { return mDescriptions; }

    private:
        enum State : uint8_t { IDLE, READING, DONE, FAILED };

        AskFn mAsk;
        void *mContext;
        bool mVerify = true;
        State mState = IDLE;
        uint32_t mUid = 0;
        uint8_t mIndex = 0;
        uint8_t mDescriptions = 0;
        uint8_t mTries = 0;
        uint8_t mVerifyTries = 0;
        bool mHaveCopy = false;
        uint32_t mCopySum = 0;
        uint32_t mAskedMs = 0;
        uint8_t mBuf[MAX_BYTES];
        uint32_t mPackets = 0; // bit n-1: packet n received

        Info mInfo;
        Channel mChannels[MAX_CHANNELS];
        uint8_t mCount = 0;

        void ask(uint32_t now);
        void retry(uint32_t now);
        void complete(uint8_t count, uint32_t now);
        void keep(const uint8_t *data, uint16_t size);
    };
}
