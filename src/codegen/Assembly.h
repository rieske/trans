#ifndef ASSEMBLY_H_
#define ASSEMBLY_H_

#include "types/SysVClass.h"

#include <ostream>
#include <string>

namespace codegen {

// An instruction and the form it leaves in the register it writes.
struct Emitted {
    std::string text;
    type::sysv::GprForm form;
};

class Assembly {
public:
    Assembly(std::ostream* ostream);
    Assembly(const Assembly&) = default;
    Assembly(Assembly&&) = default;
    ~Assembly() = default;

    Assembly& operator=(const Assembly&) = delete;
    Assembly& operator=(Assembly&&) = default;

    Assembly& operator<<(const std::string& instruction);
    Assembly& operator<<(const Emitted& instruction);

    void raw(std::string raw);
    void label(std::string label);

private:
    std::ostream* assembly;
};

} // namespace codegen

#endif // ASSEMBLY_H_
