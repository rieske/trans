#include "Register.h"

#include <utility>

namespace codegen {

Register::Register(std::string name) :
        name { std::move(name) }
{
}

const std::string& Register::getName() const {
    return name;
}

} // namespace codegen

