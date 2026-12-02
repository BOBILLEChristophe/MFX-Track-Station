/*
  L88Desc.cpp

  See L88Desc.h.
*/

#include "L88Desc.h"
#include <string.h>

namespace L88Desc
{
    static uint16_t be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }

    static uint32_t be32(const uint8_t *p)
    {
        return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
    }

    // Copies the text that starts at pos (ends with 0, or with the data);
    // returns the position after it
    static uint16_t takeString(const uint8_t *data, uint16_t size, uint16_t pos, char *out, size_t outSize)
    {
        size_t n = 0;
        while (pos < size && data[pos] != 0)
        {
            if (out != nullptr && n + 1 < outSize)
                out[n++] = (char)data[pos];
            pos++;
        }
        if (out != nullptr && outSize > 0)
            out[n] = 0;
        return pos < size ? (uint16_t)(pos + 1) : pos;
    }

    bool decodeInfo(const uint8_t *data, uint16_t size, Info &out)
    {
        if (size < 16)
            return false;
        out = Info();
        out.measures = data[0];
        out.settings = data[1];
        out.serial = be32(data + 4);
        memcpy(out.article, data + 8, 8);
        out.article[8] = 0;
        takeString(data, size, 16, out.name, sizeof(out.name));
        return true;
    }

    bool decodeChannel(const uint8_t *data, uint16_t size, Channel &out)
    {
        if (size < 8)
            return false;
        out = Channel();
        out.number = data[0];
        out.type = data[1];
        if (out.type == 1)
        {
            const uint8_t choices = data[2];
            out.choices = choices > MAX_CHOICES ? MAX_CHOICES : choices;
            out.value = data[3];
            out.low = 0;
            out.high = choices ? (uint16_t)(choices - 1) : 0;
            uint16_t pos = takeString(data, size, 8, out.label, sizeof(out.label));
            for (uint8_t k = 0; k < choices; k++)
                pos = takeString(data, size, pos, k < MAX_CHOICES ? out.choice[k] : nullptr, sizeof(out.choice[0]));
            return true;
        }
        if (out.type == 2)
        {
            out.low = be16(data + 2);
            out.high = be16(data + 4);
            out.value = be16(data + 6);
            uint16_t pos = takeString(data, size, 8, out.label, sizeof(out.label));
            pos = takeString(data, size, pos, nullptr, 0); // text of the low end
            pos = takeString(data, size, pos, nullptr, 0); // text of the high end
            takeString(data, size, pos, out.unit, sizeof(out.unit));
            return true;
        }
        return false;
    }

    uint32_t checksum(const uint8_t *data, uint16_t size)
    {
        uint32_t h = 2166136261UL;
        for (uint16_t i = 0; i < size; i++)
            h = (h ^ data[i]) * 16777619UL;
        return h;
    }

    /* ---------------------------------------------------------- Reader */

    void Reader::start(uint32_t uid, uint32_t now)
    {
        mUid = uid;
        mState = READING;
        mIndex = 0;
        mDescriptions = 0;
        mTries = 0;
        mVerifyTries = 0;
        mHaveCopy = false;
        mCount = 0;
        mInfo = Info();
        ask(now);
    }

    Channel *Reader::findChannel(uint8_t number)
    {
        for (uint8_t i = 0; i < mCount; i++)
            if (mChannels[i].number == number)
                return &mChannels[i];
        return nullptr;
    }

    void Reader::ask(uint32_t now)
    {
        mPackets = 0;
        mAskedMs = now;
        if (mAsk != nullptr)
            mAsk(mUid, mIndex, mContext);
    }

    // No complete answer: again, or give up
    void Reader::retry(uint32_t now)
    {
        if (++mTries >= TRIES)
            mState = FAILED;
        else
            ask(now);
    }

    void Reader::onFrame(uint16_t hash, uint8_t len, const uint8_t *data, uint32_t now)
    {
        if (mState != READING)
            return;
        if (len == 8)
        {
            // A packet: its number (1, 2...) in the hash field (0x0301...)
            const uint16_t n = (uint16_t)(hash - 0x0300);
            if (n >= 1 && n <= MAX_PACKETS)
            {
                memcpy(mBuf + (n - 1) * 8, data, 8);
                mPackets |= 1UL << (n - 1);
            }
            return;
        }
        if (len < 6 || be32(data) != mUid)
            return;
        if (data[4] != mIndex)
        {
            mPackets = 0; // end of an answer to an older request: its packets go
            return;
        }
        complete(data[5], now);
    }

    void Reader::complete(uint8_t count, uint32_t now)
    {
        const uint32_t all = count >= 32 ? 0xFFFFFFFFUL : ((1UL << count) - 1);
        if (count == 0 || count > MAX_PACKETS || mPackets != all)
        {
            retry(now); // a packet lost, or mixed with another answer
            return;
        }
        const uint16_t size = (uint16_t)(count * 8);
        if (mVerify)
        {
            const uint32_t sum = checksum(mBuf, size);
            if (!mHaveCopy || sum != mCopySum)
            {
                if (mHaveCopy && ++mVerifyTries >= VERIFY_TRIES)
                {
                    mState = FAILED;
                    return;
                }
                mHaveCopy = true;
                mCopySum = sum;
                ask(now); // the second copy
                return;
            }
        }
        keep(mBuf, size);
        mTries = 0;
        mVerifyTries = 0;
        mHaveCopy = false;
        if (mDescriptions != 0 && mIndex + 1 < mDescriptions)
        {
            mIndex++;
            ask(now);
        }
        else
            mState = mDescriptions != 0 ? DONE : FAILED;
    }

    void Reader::keep(const uint8_t *data, uint16_t size)
    {
        if (mIndex == 0)
        {
            if (decodeInfo(data, size, mInfo))
                mDescriptions = (uint8_t)(1 + mInfo.measures + mInfo.settings);
            return;
        }
        if (mIndex <= mInfo.measures)
            return; // measurement channel: none on the L88
        Channel c;
        if (!decodeChannel(data, size, c))
            return;
        Channel *same = findChannel(c.number);
        if (same != nullptr)
            *same = c;
        else if (mCount < MAX_CHANNELS)
            mChannels[mCount++] = c;
    }

    void Reader::poll(uint32_t now)
    {
        if (mState == READING && now - mAskedMs >= ANSWER_MS)
            retry(now);
    }
}
