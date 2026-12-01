#ifndef REGISTER_H_
#define REGISTER_H_

#include <string>

namespace codegen {

class Register {
public:
    explicit Register(std::string name);
    Register(const Register&) = delete;
    Register(Register&&) = delete;

    Register& operator=(const Register&) = delete;
    Register& operator=(Register&&) = delete;

    const std::string& getName() const;

private:
    std::string name;
};

} // namespace codegen

#endif // REGISTER_H_
