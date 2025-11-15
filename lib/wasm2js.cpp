/*
 * Copyright 2015 WebAssembly Community Group participants
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

//
// wasm2js web interface - Emscripten bindings for browser usage
//

#include <emscripten/bind.h>
#include <emscripten/val.h>
#include <sstream>
#include <string>
#include <fstream>
#include <cstdio>

#include "wasm2js.h"
#include "parser/wat-parser.h"
#include "pass.h"
#include "support/colors.h"
#include "support/file.h"
#include "wasm-binary.h"
#include "wasm-io.h"
#include "wasm-validator.h"

using namespace emscripten;
using namespace wasm;
using namespace cashew;

// Helper function to optimize wasm before conversion
static void optimizeWasm(Module& wasm, PassOptions options) {
  struct OptimizeForJS : public WalkerPass<PostWalker<OptimizeForJS>> {
    bool isFunctionParallel() override { return true; }

    std::unique_ptr<Pass> create() override {
      return std::make_unique<OptimizeForJS>();
    }

    void visitBinary(Binary* curr) {
      if (curr->op == SubInt32) {
        if (auto* c = curr->right->dynCast<Const>()) {
          if (c->value.geti32() < 0) {
            curr->op = AddInt32;
            c->value = c->value.neg();
          }
        }
      }
    }
  };

  PassRunner runner(&wasm, options);
  OptimizeForJS().run(&runner, &wasm);
}

// Helper function to print JS AST to string
static void printJSToOutput(Ref ast, Output& output) {
  JSPrinter jser(true, true, ast);
  jser.printAst();
  output << jser.buffer << '\n';
}

// Helper to convert wasm module to JS string
static std::string processWasmModule(Module& wasm, int optimizeLevel) {
  // Set up options
  PassOptions passOptions;
  passOptions.optimizeLevel = optimizeLevel;
  passOptions.shrinkLevel = 0;
  passOptions.validate = true;

  // Validate the module
  if (!WasmValidator().validate(wasm)) {
    return "Error: Invalid WebAssembly module - validation failed";
  }

  // Optimize if requested
  if (optimizeLevel > 0) {
    try {
      optimizeWasm(wasm, passOptions);
    } catch (const std::exception& e) {
      return std::string("Error during optimization: ") + e.what();
    }
  }

  // Convert to JS
  Wasm2JSBuilder::Flags flags;
  flags.debug = false;
  flags.pedantic = false;
  flags.emscripten = false;
  flags.allowAsserts = false;
  
  try {
    Wasm2JSBuilder wasm2js(flags, passOptions);
    auto js = wasm2js.processWasm(&wasm, "asmFunc");

    // Create a temporary file to capture output
    const char* tmpname = "/tmp/wasm2js_output.js";
    {
      Output output(tmpname, Flags::Text);
      Wasm2JSGlue glue(wasm, output, flags, "asmFunc");
      glue.emitPre();
      printJSToOutput(js, output);
      glue.emitPost();
    }

    // Read the output back
    std::string result = read_file<std::string>(tmpname, Flags::Text);
    std::remove(tmpname);
    
    return result;
  } catch (const std::exception& e) {
    return std::string("Error during conversion: ") + e.what();
  }
}

// Main conversion function for binary wasm - takes Uint8Array from JavaScript
std::string convertWasmToJSFromBytes(const val& uint8Array, int optimizeLevel) {
  try {
    unsigned int length = uint8Array["length"].as<unsigned int>();
    
    if (length == 0) {
      return "Error: Empty WASM binary data";
    }

    // Create a vector and copy bytes directly from the Uint8Array
    std::vector<char> buffer(length);
    
    // Copy data from JavaScript Uint8Array to our buffer
    for (unsigned int i = 0; i < length; i++) {
      buffer[i] = uint8Array[i].as<unsigned char>();
    }

    Module wasm;
    
    try {
      WasmBinaryReader reader(wasm, FeatureSet::All, buffer);
      reader.read();
    } catch (const ParseException& p) {
      std::stringstream ss;
      ss << "Parse Error: " << p.text;
      return ss.str();
    }

    return processWasmModule(wasm, optimizeLevel);
  } catch (const std::bad_alloc& e) {
    return "Error: Out of memory";
  } catch (const std::exception& e) {
    return std::string("Error: ") + e.what();
  } catch (...) {
    return "Error: Unknown error occurred during conversion. The WASM file may be corrupted or use unsupported features.";
  }
}
std::string convertWasmToJS(const std::string& wasmBinary, int optimizeLevel) {
  try {
    if (wasmBinary.empty()) {
      return "Error: Empty WASM binary data";
    }

    Module wasm;
    
    // Parse the binary wasm using WasmBinaryReader
    std::vector<char> buffer(wasmBinary.begin(), wasmBinary.end());
    
    try {
      WasmBinaryReader reader(wasm, FeatureSet::All, buffer);
      reader.read();
    } catch (const ParseException& p) {
      std::stringstream ss;
      ss << "Parse Error: " << p.text;
      return ss.str();
    }

    // Set up options
    PassOptions passOptions;
    passOptions.optimizeLevel = optimizeLevel;
    passOptions.shrinkLevel = 0;
    passOptions.validate = true;

    // Validate the module
    if (!WasmValidator().validate(wasm)) {
      return "Error: Invalid WebAssembly module - validation failed";
    }

    // Optimize if requested
    if (optimizeLevel > 0) {
      try {
        optimizeWasm(wasm, passOptions);
      } catch (const std::exception& e) {
        return std::string("Error during optimization: ") + e.what();
      }
    }

    // Convert to JS
    Wasm2JSBuilder::Flags flags;
    flags.debug = false;
    flags.pedantic = false;
    flags.emscripten = false;
    flags.allowAsserts = false;
    
    try {
      Wasm2JSBuilder wasm2js(flags, passOptions);
      auto js = wasm2js.processWasm(&wasm, "asmFunc");

      // Create a temporary file to capture output
      const char* tmpname = "/tmp/wasm2js_output.js";
      {
        Output output(tmpname, Flags::Text);
        Wasm2JSGlue glue(wasm, output, flags, "asmFunc");
        glue.emitPre();
        printJSToOutput(js, output);
        glue.emitPost();
      } // Output destructor closes file

      // Read the output back
      std::string result = read_file<std::string>(tmpname, Flags::Text);
      std::remove(tmpname);
      
      return result;
    } catch (const std::exception& e) {
      return std::string("Error during conversion: ") + e.what();
    }
  } catch (const std::bad_alloc& e) {
    return "Error: Out of memory";
  } catch (const std::exception& e) {
    return std::string("Error: ") + e.what();
  } catch (...) {
    return "Error: Unknown error occurred during conversion. The WASM file may be corrupted or use unsupported features.";
  }
}

// Main conversion function for WAT text format
std::string convertWatToJS(const std::string& watText, int optimizeLevel) {
  try {
    if (watText.empty()) {
      return "Error: Empty WAT input";
    }

    // Parse WAT text
    auto parsed = WATParser::parseScript(watText);
    if (auto* err = parsed.getErr()) {
      return std::string("Parse Error: ") + err->msg;
    }

    auto script = std::move(*parsed);
    if (script.empty()) {
      return "Error: No module found in input";
    }

    // Extract the first module
    std::shared_ptr<Module> wasm;
    if (auto* mod = std::get_if<WATParser::WASTModule>(&script[0].cmd)) {
      if (auto* w = std::get_if<std::shared_ptr<Module>>(mod)) {
        wasm = *w;
      }
    }

    if (!wasm) {
      return "Error: No valid module found in script";
    }

    return processWasmModule(*wasm, optimizeLevel);
  } catch (const std::bad_alloc& e) {
    return "Error: Out of memory";
  } catch (const std::exception& e) {
    return std::string("Error: ") + e.what();
  } catch (...) {
    return "Error: Unknown error occurred during conversion. The WAT input may be malformed or use unsupported features.";
  }
}

// Emscripten bindings
EMSCRIPTEN_BINDINGS(wasm2js) {
  function("convertWasmToJSFromBytes", &convertWasmToJSFromBytes);
  function("convertWatToJS", &convertWatToJS);
}
