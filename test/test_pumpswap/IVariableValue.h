#pragma once

#include <cstdint>
#include <type_traits>
#include <variant>

#include "IPrimitive.h"

namespace MadMax
{
    using VariableValue = std::variant<uint64_t>;

    class IVariableValue : public IPrimitive
    {
    public:
        virtual ~IVariableValue() = default;
        virtual VariableValue GetVariantValue() const = 0;
        virtual bool SetVariantValue(const VariableValue &value) = 0;
    };
}
