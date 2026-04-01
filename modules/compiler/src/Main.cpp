/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#include <indigo/Version.hpp>
#include "indigo/Compiler.hpp"
#include "indigo/FileIO.hpp"
#include "indigo/ir/Binary.hpp"
#include "indigo/ir/Printer.hpp"

#include <CLI/CLI.hpp>

#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace indigo;

namespace indigo {


    static bool writeBytes(const std::string& path, const std::vector<u8>& bytes)
    {
        std::ofstream output(path, std::ios::binary);
        if (!output)
            return false;
        output.write(reinterpret_cast<const char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
        output.close();
        return output.good();
    }


} // namespace indigo

int main(int argc, char** argv)
{
    CLI::App app{ "Indigo compiler" };
    app.set_version_flag("--version", "idcompiler " INDIGO_PRODUCT_VERSION);
    std::string inputPath;
    std::string outputPath;
    bool includeDebug = false;

    auto* compile = app.add_subcommand("compile", "Compile Indigo source to INDI binary");
    compile->add_option("input", inputPath, "Input .ind source file")->required();
    compile->add_option("-o,--output", outputPath, "Output .indi file")->required();
    compile->add_flag("--debug", includeDebug, "Include source debug information");

    std::string binaryPath;
    auto* verify = app.add_subcommand("verify", "Verify an INDI binary");
    verify->add_option("input", binaryPath, "Input .indi file")->required();

    auto* dump = app.add_subcommand("dump", "Print an INDI module");
    dump->add_option("input", binaryPath, "Input .indi file")->required();

    try {
        app.parse(argc, argv);
    }
    catch (const CLI::ParseError& error) {
        return app.exit(error);
    }

    try {
        if (*compile) {
            indigo::Module module;
            std::vector<std::string> sources;
            if (!indigo::compileFile(inputPath, module, std::cerr, sources))
                return 1;
            if (std::filesystem::exists(outputPath)) {
                for (const auto& source : sources) {
                    if (std::filesystem::equivalent(source, outputPath)) {
                        std::cerr << "error: output would overwrite source file: " << source << '\n';
                        return 1;
                    }
                }
            }
            const auto bytes = indigo::serialize(
                module, indigo::WriteOptions{ includeDebug });
            if (!indigo::writeBytes(outputPath, bytes)) {
                std::cerr << "error: cannot write output file: " << outputPath << "\n";
                return 1;
            }
            return 0;
        }

        if (*verify || *dump) {
            std::vector<indigo::u8> bytes;
            if (!indigo::readFileBytes(binaryPath, bytes)) {
                std::cerr << "error: cannot read binary file: " << binaryPath << "\n";
                return 1;
            }
            if (*verify) {
                const auto errors = indigo::verify(bytes);
                for (const auto& error : errors)
                    std::cerr << "error at " << error.offset << ": " << error.message << "\n";
                return errors.empty() ? 0 : 1;
            }
            const auto result = indigo::deserialize(bytes);
            if (!result.ok()) {
                for (const auto& error : result.errors)
                    std::cerr << "error at " << error.offset << ": " << error.message << "\n";
                return 1;
            }
            std::cout << indigo::TextPrinter{}.print(result.module);
            return 0;
        }

        std::cout << app.help() << '\n';
        return 0;
    }
    catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
}
