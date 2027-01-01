#pragma once

#include <algorithm>
#include <cstring>
#include <memory>
#include <ostream>
#include <streambuf>
#include <vector>

namespace omw3ds
{
    // The memory a saved game is written to before it goes to the file. std::stringstream keeps it in one block and
    // doubles it: a save past 1 MB asked for 2 MB in one piece, which a fragmented heap didn't have any more, and the
    // game ended while autosaving. Here it grows by 64 KB blocks. Write only, as ESM::ESMWriter uses it (it seeks
    // back to fill in the record sizes).
    class SaveBuffer : public std::streambuf
    {
    public:
        void writeTo(std::ostream& out) const
        {
            for (std::size_t at = 0; at < mSize; at += sBlock)
                out.write(mBlocks[at / sBlock].get(), static_cast<std::streamsize>(std::min(sBlock, mSize - at)));
        }

    protected:
        std::streamsize xsputn(const char* data, std::streamsize count) override
        {
            std::size_t left = static_cast<std::size_t>(count);
            while (left > 0)
            {
                if (mPos / sBlock == mBlocks.size())
                    mBlocks.emplace_back(new char[sBlock]);
                const std::size_t offset = mPos % sBlock;
                const std::size_t part = std::min(left, sBlock - offset);
                std::memcpy(mBlocks[mPos / sBlock].get() + offset, data, part);
                data += part;
                left -= part;
                mPos += part;
                mSize = std::max(mSize, mPos);
            }
            return count;
        }

        int_type overflow(int_type c) override
        {
            if (!traits_type::eq_int_type(c, traits_type::eof()))
            {
                const char value = traits_type::to_char_type(c);
                xsputn(&value, 1);
            }
            return traits_type::not_eof(c);
        }

        pos_type seekoff(off_type offset, std::ios_base::seekdir from, std::ios_base::openmode) override
        {
            off_type base = 0;
            if (from == std::ios_base::cur)
                base = off_type(mPos);
            else if (from == std::ios_base::end)
                base = off_type(mSize);
            if (base + offset < 0 || base + offset > off_type(mSize))
                return pos_type(off_type(-1));
            mPos = static_cast<std::size_t>(base + offset);
            return pos_type(off_type(mPos));
        }

        pos_type seekpos(pos_type position, std::ios_base::openmode mode) override
        {
            return seekoff(off_type(position), std::ios_base::beg, mode);
        }

    private:
        static constexpr std::size_t sBlock = 64 * 1024;
        std::vector<std::unique_ptr<char[]>> mBlocks;
        std::size_t mSize = 0;
        std::size_t mPos = 0;
    };
}
