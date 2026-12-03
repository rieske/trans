#include "TestFixtures.h"

#include "driver/Compiler.h"
#include "driver/Driver.h"
#include "scanner/Scanner.h"
#include "scanner/Token.h"
#include "semantic_analyzer/SemanticAnalyzer.h"
#include "translation_unit/TranslationUnit.h"
#include "gmock/gmock-matchers.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <streambuf>
#include <string>
#include <sys/stat.h>

#include "ResourceHelpers.h"
#include "util/LogManager.h"
#include "util/Logger.h"
#include "util/Process.h"
#include "util/SourcePath.h"

using namespace testing;

std::string readFileContents(std::string filename) {
    std::ifstream inputStream(filename);
    if (!inputStream) {
        throw std::runtime_error { "unable to read file: " + filename };
    }
    std::string content;
    inputStream.seekg(0, std::ios::end);
    content.reserve(static_cast<std::size_t>(inputStream.tellg()));
    inputStream.seekg(0, std::ios::beg);
    content.assign(std::istreambuf_iterator<char>(inputStream), std::istreambuf_iterator<char>());
    return content;
}

namespace {

AssemblyDialect dialectFromEnvironment() {
    const char* raw = std::getenv("TRANS_ASM_DIALECT");
    if (raw == nullptr || raw[0] == '\0' || std::string(raw) == "intel") {
        return AssemblyDialect::Intel;
    }
    if (std::string(raw) == "att") {
        return AssemblyDialect::AtAndT;
    }
    throw std::runtime_error {
            std::string("TRANS_ASM_DIALECT must be 'intel' or 'att' (got '") + raw + "')" };
}

const AssemblyDialect kFunctionalTestDialect = dialectFromEnvironment();

int optLevelFromEnvironment() {
    const char* raw = std::getenv("TRANS_OPT_LEVEL");
    if (raw == nullptr || raw[0] == '\0') {
        return 1;
    }
    const std::string value { raw };
    if (value.find_first_not_of("0123456789") != std::string::npos) {
        throw std::runtime_error {
                "TRANS_OPT_LEVEL must be a non-negative integer (got '" + value + "')" };
    }
    return std::stoi(value);
}

const int kFunctionalTestOptLevel = optLevelFromEnvironment();

} // namespace

std::string functionalTestDialectTag() {
    return assemblyDialectTag(kFunctionalTestDialect);
}

std::string functionalTestOptFlag() {
    return "-O" + std::to_string(kFunctionalTestOptLevel);
}

std::string functionalTestMatrixTag() {
    return functionalTestDialectTag() + "_O" + std::to_string(kFunctionalTestOptLevel);
}

std::vector<std::string> functionalTestFlags(std::vector<std::string> extra) {
    extra.insert(extra.begin(), functionalTestOptFlag());
    extra.insert(extra.begin(), "-masm=" + functionalTestDialectTag());
    return extra;
}

std::string Program::executablePathFor(const std::string& sourcePath) {
    return sourcePath + ".out";
}

std::string Program::outputPathFor(const std::string& sourcePath) {
    return sourcePath + ".execution.output";
}

Program::Program(std::string programName) :
        programName{programName},
        sourceFilePath{getTestResourcePath("programs/" + programName + ".c")} {
    remove(executablePathFor(sourceFilePath).c_str());
    remove(outputPathFor(sourceFilePath).c_str());
}

void Program::addCompilerArg(std::string arg) {
    extraCompilerArgs.push_back(std::move(arg));
}

int Program::compileOnce(bool verbose) {
    std::vector<std::string> arguments{"trans", "--resources=" + getResourcesBaseDir()};
    const auto matrixFlags = functionalTestFlags();
    arguments.insert(arguments.end(), matrixFlags.begin(), matrixFlags.end());
    arguments.insert(arguments.end(), extraCompilerArgs.begin(), extraCompilerArgs.end());
    arguments.push_back(sourceFilePath);
    std::vector<char *> argv;
    for (const auto &arg : arguments) {
        argv.push_back((char *)arg.data());
    }
    argv.push_back(nullptr);

    std::stringstream outputStream;
    std::stringstream errorStream;
    int exitCode = 0;

    LogManager::withOutputStreamsForTesting(outputStream, errorStream, [&argv, &exitCode]() {
        Driver transDriver{};
        exitCode = transDriver.run((int)argv.size() - 1, argv.data());
    });
    if (verbose) {
        std::cout << "[matrix=" << functionalTestMatrixTag() << "]\n" << outputStream.str();
    }

    compilationErrors = errorStream.str();
    if (exitCode != 0 && !compilationErrors.empty()) {
        std::cerr << "[matrix=" << functionalTestMatrixTag() << "]\n" << compilationErrors;
    }
    return exitCode;
}

void Program::compile(bool verbose) {
    compilationErrors.clear();
    compiled = (compileOnce(verbose) == 0);
}

void Program::run() {
    assertCompiled();
    const std::string outFile = outputPathFor(sourceFilePath);
    remove(outFile.c_str());
    util::runProcessOrThrow({executablePathFor(sourceFilePath)}, {}, outFile);
    executed = true;
}

void Program::run(std::string input) {
    assertCompiled();
    const std::string outFile = outputPathFor(sourceFilePath);
    remove(outFile.c_str());
    // Match prior `echo '...' | prog` behavior: stdin text ends with a newline.
    util::runProcessOrThrow({executablePathFor(sourceFilePath)}, input + "\n", outFile);
    executed = true;
}

void Program::runAndExpect(std::string expectedOutput) {
    run();
    assertOutputEquals(expectedOutput);
}

void Program::runAndExpect(std::string input, std::string expectedOutput) {
    run(input);
    assertOutputEquals(expectedOutput);
}

void Program::assertOutputEquals(std::string expectedOutput) const {
    assertExecuted();
    SCOPED_TRACE(std::string("matrix=") + functionalTestMatrixTag());
    EXPECT_THAT(readFileContents(outputPathFor(sourceFilePath)), Eq(expectedOutput));
}

void Program::assertCompilationErrors(std::string expectedErrorFragment) const {
    if (compiled) {
        throw std::runtime_error{"Program is compiled without errors."};
    }
    SCOPED_TRACE(std::string("matrix=") + functionalTestMatrixTag());
    EXPECT_THAT(compilationErrors, HasSubstr(expectedErrorFragment));
}

std::string Program::getCompilationErrors() const {
    return compilationErrors;
}

std::string Program::getOutputFilePath() const {
    assertExecuted();
    return outputPathFor(sourceFilePath);
}

std::string Program::getExecutableFilePath() const {
    return executablePathFor(sourceFilePath);
}

std::string Program::getSourceFilePath() const { return sourceFilePath; }

std::string Program::getAssemblyFilePath() const {
    return util::withExtension(sourceFilePath, ".s");
}

std::string Program::readAssembly() const {
    assertCompiled();
    const std::string path = getAssemblyFilePath();
    try {
        return readFileContents(path);
    } catch (const std::runtime_error&) {
        throw std::runtime_error { "assembly not found (compile with -save-temps): " + path };
    }
}

void Program::assertCompiled() const {
    if (!compiled) {
        throw std::runtime_error{
                std::string("Program is not compiled [matrix=") + functionalTestMatrixTag() + "]."};
    }
}

void Program::assertExecuted() const {
    if (!executed) {
        throw std::runtime_error{
                std::string("Program has not executed [matrix=") + functionalTestMatrixTag() + "]."};
    }
}

namespace {

std::string uniqueProgramNameForCurrentTest() {
    const auto *info = ::testing::UnitTest::GetInstance()->current_test_info();
    if (info == nullptr) {
        throw std::logic_error("SourceProgram requires an active gtest (current_test_info is null)");
    }
    std::string name = std::string(info->test_suite_name()) + "_" + info->name()
            + "_" + functionalTestMatrixTag();
    for (char &c : name) {
        if (c == '/' || c == '\\') {
            c = '_';
        }
    }
    return name;
}

} // namespace

SourceProgram::SourceProgram(std::string sourceCode, std::vector<std::string> extraArgs) :
        Program{"tmp/" + uniqueProgramNameForCurrentTest()},
        programDirectory{getTestResourcePath("programs/tmp/")} {
    for (auto& arg : extraArgs) {
        addCompilerArg(std::move(arg));
    }
    ensureDirectory(programDirectory);

    std::ofstream programFile{getSourceFilePath()};
    programFile << sourceCode;
    programFile.close();
}

SourceProgram::~SourceProgram() {
    if (::testing::Test::HasFailure()) {
        return;
    }
    // The driver appends (.c.o, .c.out) for some artifacts and replaces the extension
    // (.s, .i) for others, so match the stem rather than the file name.
    const std::filesystem::path source { getSourceFilePath() };
    const std::string stem = source.stem().string() + ".";
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator { programDirectory, ec }) {
        if (entry.path().filename().string().rfind(stem, 0) == 0) {
            std::filesystem::remove(entry.path(), ec);
        }
    }
}

void expectMatchesGcc(SourceProgram& program) {
    const std::string counter = program.getSourceFilePath() + ".counter.o";
    util::runProcessOrThrow({ "gcc", "-c", "-o", counter, getTestResourcePath("programs/volatileAccessCounter.c") });
    const std::string reference = program.getSourceFilePath() + ".gcc";
    const auto build = util::runProcess({ "gcc", "-w", "-O0", "-fsanitize=undefined", "-fsanitize-trap=all",
            "-o", reference, program.getSourceFilePath(), counter });
    ASSERT_EQ(build.exitCode, 0) << build.stderrOutput;
    const auto expected = util::runProcess({ reference });
    if (expected.exitCode == 128 + SIGILL) {
        GTEST_SKIP() << "undefined behavior in the gcc reference run";
    }
    ASSERT_EQ(expected.exitCode, 0) << expected.stderrOutput;

    program.addCompilerArg(counter);
    program.addCompilerArg("-o");
    program.addCompilerArg(program.getExecutableFilePath());
    program.compile();
    program.runAndExpect(expected.stdoutOutput);
}
