#ifndef SYMBOLS_ANNOTATIONTYPES_H_
#define SYMBOLS_ANNOTATIONTYPES_H_

// Shared annotation slot types used by AnnotationStore (SA→CG product).
// Keep this header free of FunctionEntry / frame types so store TUs stay light.

namespace symbols {

enum class ValueSlot {
    Result,
    // Production address temp for this expression (members, arrays, *).
    Lvalue,
    // Switch comparison temp.
    CaseTemp,
    // Declarator object symbol (global/local storage).
    Holder,
    // Implicit convert destination (float/int width, or bool 0/1).
    Conversion,
    // The register-sized volatile scalar object an expression designates; Result is a load of it
    // unless the expression is used as an object.
    Object,
};

enum class LabelSlot {
    Primary,
    Target,
    Falsy,
    Truthy,
    Exit,
    LoopEntry,
    LoopContinue,
    LoopExit,
};

} // namespace symbols

#endif // SYMBOLS_ANNOTATIONTYPES_H_
