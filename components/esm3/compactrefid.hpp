#ifndef OPENMW_COMPONENTS_ESM3_COMPACTREFID_H
#define OPENMW_COMPONENTS_ESM3_COMPACTREFID_H

// Nintendo 3DS: a RefId that is empty or a string, in 4 bytes instead of 16. Morrowind with both expansions has ~37000
// dialogue lines of eight such IDs each (~3.5 MB less).

#include <stdexcept>
#include <string>
#include <string_view>

#include <components/esm/refid.hpp>

namespace ESM
{
    class CompactRefId
    {
    public:
        CompactRefId() = default;

        CompactRefId& operator=(const RefId& value)
        {
            if (value.empty())
                mValue = StringRefId();
            else if (const StringRefId* string = value.getIf<StringRefId>())
                mValue = *string;
            else
                throw std::runtime_error("Not a string ID: " + value.toDebugString());
            return *this;
        }

        operator RefId() const { return empty() ? RefId() : RefId(mValue); }

        bool empty() const { return mValue.getValue().empty(); }

        const std::string& getRefIdString() const { return mValue.getValue(); }

        std::string serializeText() const { return RefId(*this).serializeText(); }

        bool operator==(const CompactRefId& other) const { return mValue == other.mValue; }

        bool operator==(const RefId& other) const { return RefId(*this) == other; }

        bool operator==(std::string_view other) const { return mValue == other; }

    private:
        StringRefId mValue;
    };
}

#endif
