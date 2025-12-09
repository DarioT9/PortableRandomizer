#include "core/structs.h"
#include "core/constraints.h"
#include "solver/svmodel.h"
#include "parsing/json_parser.h"
#include <iostream>
#include <cstring>
#include <fstream>
#include <sstream>
#include <regex>
#include <vector>
#include <variant>

#include "vpi_user.h"
#include "sv_vpi_user.h"

using VariantVector = std::variant<std::vector<int>, std::vector<float>, std::vector<bool>>;

// Global state
bool dpiDebug = false;
bool initialized = false;
ParsedData parsedData;

struct DPIConfig {
    std::string inputFile;
    uint32_t seed = 0;
    int count = 1;
    bool useRandomSeed = true;
    bool enableDebug = false;
};

extern "C" void allocate_size(const char* class_name, const char* instance, const char* array_name, int size);

template<typename T>
void hdl_set_value(const char* signal_path, T value, bool deposit = true) {
    if (dpiDebug) {
        if constexpr (std::is_same_v<T,int>)
            std::cout << "DPI: Setting integer " << signal_path << " = " << value << std::endl;
        else if constexpr (std::is_same_v<T,double>)
            std::cout << "DPI: Setting real " << signal_path << " = " << value << std::endl;
        else if constexpr (std::is_same_v<T,bool>)
            std::cout << "DPI: Setting bit " << signal_path << " = " << (value ? "1" : "0") << std::endl;
    }


    int index = -1;
    std::string base_path(signal_path);
    std::string path = base_path;

    // If name ends in ".size()", simply set the size of the dynamic array
    size_t sizePos = base_path.rfind(".size()");
    if (sizePos != std::string::npos) {
        path = base_path.substr(0, sizePos);
    } else {
        size_t pos = base_path.find('[');

        // Handle array indexing
        if (pos != std::string::npos) {
            path = base_path.substr(0, pos);

            size_t end_bracket = base_path.find(']', pos);
            if (end_bracket == std::string::npos) {
                std::cerr << "DPI Error: Cannot find closing bracket for array index in " << signal_path << std::endl;
                return;
            }

            std::string index_str = base_path.substr(pos + 1, end_bracket - pos - 1);
            try {
                index = std::stoi(index_str);
            } catch (const std::exception& e) {
                std::cerr << "DPI Error: Invalid array index '" << index_str << "' in " << signal_path << std::endl;
                return;
            }
        }
    }

    vpiHandle signal_handle = vpi_handle_by_name(const_cast<char*>(path.c_str()), NULL);
    if (index != -1) signal_handle = vpi_handle_by_index(signal_handle, index);

    if (!signal_handle) {
        std::cerr << "DPI Error: Cannot find signal: " << path << std::endl;
        return;
    }

    s_vpi_value vpi_value;
    if constexpr (std::is_same_v<T,int> || std::is_same_v<T,bool>) {
        vpi_value.format = vpiIntVal;
        vpi_value.value.integer = std::is_same_v<T,bool> ? (value ? 1 : 0) : value;
    } else if constexpr (std::is_same_v<T,double>) {
        vpi_value.format = vpiRealVal;
        vpi_value.value.real = value;
    } else {
        static_assert(sizeof(T) == 0, "Unsupported type for hdl_set_value");
    }

    if (deposit) {
        vpi_put_value(signal_handle, &vpi_value, NULL, vpiNoDelay);
    } else {
        vpi_put_value(signal_handle, &vpi_value, NULL, vpiForceFlag);
    }
}

// Get the type name of a SystemVerilog object
std::string getSignalTypeName(const char* signal_path) {
    vpiHandle signal_handle = vpi_handle_by_name(const_cast<char*>(signal_path), NULL);
    if (signal_handle == NULL) {
        std::cerr << "DPI Error: Cannot find signal: " << signal_path << std::endl;
        return "";
    }

    vpiHandle type_handle = vpi_handle(vpiTypespec, signal_handle);
    if (type_handle) {
        char* type_name = vpi_get_str(vpiName, type_handle);
        if (type_name) {
            return std::string(type_name);
        }
    }
    
    // Fallback: try to get the type from the signal itself
    char* def_name = vpi_get_str(vpiDefName, signal_handle);
    if (def_name) {
        return std::string(def_name);
    }
    
    return "";
}

// Initialize the DPI system
void initialize() {
    if (initialized) {
        return;
    }

    std::string inputFile = JSON_FILE_PATH;

    try {
        // Check if the input file exists
        std::ifstream testFile(inputFile);
        if (!testFile.good()) {
            std::cerr << "DPI Error: JSON file not found at: " << inputFile << std::endl;
            return;
        }

        // Parse the JSON file
        if (dpiDebug) {
            std::cout << "DPI: Parsing JSON file: " << inputFile << std::endl;
        }
        
        parsedData = parseJsonFile(inputFile);
        
        initialized = true;

        if (dpiDebug) {
            std::cout << "=== DPI DEBUG: Parsed JSON content ===" << std::endl;
            std::cout << "Module name: " << parsedData.moduleName << std::endl;
            std::cout << "Found " << parsedData.classTypes.size() << " class types:" << std::endl;
            
            for (const auto& [className, classType] : parsedData.classTypes) {
                std::cout << "  Class: " << className << std::endl;
                std::cout << "    Properties: " << classType.properties.size() << std::endl;
                
                int randProperties = 0;
                for (const auto& [propName, prop] : classType.properties) {
                    if (prop.randMode == "Rand" || prop.randMode == "RandC") {
                        randProperties++;
                        std::cout << "      " << propName << " (randMode: " << prop.randMode 
                                  << ", type: " << prop.typeName << ")" << std::endl;
                    }
                }
                
                std::cout << "    Randomizable properties: " << randProperties << std::endl;
                std::cout << "    Constraint blocks: " << classType.constraintBlocks.size() << std::endl;
                
                for (const auto& block : classType.constraintBlocks) {
                    std::cout << "      Block '" << block.name << "' with " 
                              << block.constraints.size() << " constraints" << std::endl;
                }
            }
            std::cout << "=== END DPI DEBUG ===" << std::endl;
        }
    } catch (const std::exception& e) {
        std::cerr << "DPI Error during initialization: " << e.what() << std::endl;
        return;
    }
}

// Apply randomized values to SystemVerilog signals
void applyRandomizedValues(std::string signal_type, const char* signal_path, const RandomizationResult& result) {

    if (dpiDebug) {
        std::cout << "DPI: Applying " << result.values.size() << " randomized values to " 
                << signal_path << " of type " << signal_type << std::endl;
    }
    std::map<std::string, VariantVector> dynamicArrays;

    for (const auto& [arrayName, sizeValuePtr] : result.array_sizes) {
        if (sizeValuePtr) {
            const VariableValue& sizeValue = *sizeValuePtr;

            std::string path(signal_path);

            size_t pos = path.rfind('.');

            std::string instanceName;
            if (pos != std::string::npos) {
                instanceName = path.substr(pos + 1);
            } else {
                instanceName = path; // No dot found, use full path
            }
            
            if (sizeValue.isInteger()) {
                allocate_size(signal_type.c_str(), instanceName.c_str(), arrayName.c_str(), sizeValue.asInteger());
            }

            auto it = result.values.find(arrayName + "[0]");    // Check type from first element
            if (it != result.values.end()) {
                const VariableValue& firstElemValue = it->second;
                if (firstElemValue.isInteger()) {
                    dynamicArrays[arrayName] = std::vector<int>(sizeValue.asInteger(), 0);
                } else if (firstElemValue.isFloat()) {
                    dynamicArrays[arrayName] = std::vector<float>(sizeValue.asInteger(), 0.0f);
                } else if (firstElemValue.isBoolean()) {
                    dynamicArrays[arrayName] = std::vector<bool>(sizeValue.asInteger(), false);
                }
            }
        }
    }

    for (const auto& [varName, value] : result.values) {
        if (varName.find("size()") != std::string::npos) continue;  // Skip size() entries, already handled

        if (varName.find('[') != std::string::npos) {
            size_t bracketPos = varName.find('[');
            std::string arrayName = varName.substr(0, bracketPos);

            auto it = dynamicArrays.find(arrayName);
            if (it != dynamicArrays.end()) {
                size_t endBracketPos = varName.find(']', bracketPos);
                if (endBracketPos != std::string::npos) {
                    std::string indexStr = varName.substr(bracketPos + 1, endBracketPos - bracketPos - 1);
                    int index = std::stoi(indexStr);

                    if (value.isInteger()) {
                        std::get<std::vector<int>>(it->second)[index] = value.asInteger();
                    } else if (value.isFloat()) {
                        std::get<std::vector<float>>(it->second)[index] = value.asFloat();
                    } else if (value.isBoolean()) {
                        std::get<std::vector<bool>>(it->second)[index] = value.asBoolean();
                    }
                    continue; // Move to next variable
                }
            }
        }

        std::string full_signal_name = std::string(signal_path) + "." + varName;
        
        if (dpiDebug) {
            std::cout << "DPI: Applying " << full_signal_name << " = " 
                      << value.toString() << " (type: " 
                      << (value.isInteger() ? "int" : value.isFloat() ? "float" : "bool") << ")" << std::endl;
        }
        
        try {
            // Call the correct template specialization explicitly
            if (value.isInteger()) {
                hdl_set_value<int>(full_signal_name.c_str(), value.asInteger(), true);
            } else if (value.isFloat()) {
                hdl_set_value<double>(full_signal_name.c_str(), value.asFloat(), true);
            } else if (value.isBoolean()) {
                hdl_set_value<bool>(full_signal_name.c_str(), value.asBoolean(), true);
            } else {
                std::cerr << "DPI Warning: Unknown value type for " << full_signal_name << std::endl;
            }
        } catch (const std::exception& e) {
            std::cerr << "DPI Error setting " << full_signal_name << ": " << e.what() << std::endl;
        }
    }

    // Now set the dynamic arrays
    for (const auto& [arrayName, vecVariant] : dynamicArrays) {
        std::string full_array_name = std::string(signal_path) + "." + arrayName;
        vpiHandle array_handle = vpi_handle_by_name(const_cast<char*>(full_array_name.c_str()), NULL);
        if (!array_handle) {
            std::cerr << "DPI Error: Cannot find array signal: " << full_array_name << std::endl;
            continue;
        }
        vpiHandle iter = vpi_iterate(vpiReg, array_handle);
        if (!iter) {
            std::cerr << "DPI Error: Cannot iterate over array: " << full_array_name << std::endl;
            continue;
        }

        int index = 0;
        vpiHandle elem_handle;
        while ((elem_handle = vpi_scan(iter)) != NULL) {
            s_vpi_value vpi_value;
            if (std::holds_alternative<std::vector<int>>(vecVariant)) {
                const auto& vec = std::get<std::vector<int>>(vecVariant);
                vpi_value.format = vpiIntVal;
                vpi_value.value.integer = vec[index];
            } else if (std::holds_alternative<std::vector<float>>(vecVariant)) {
                const auto& vec = std::get<std::vector<float>>(vecVariant);
                vpi_value.format = vpiRealVal;
                vpi_value.value.real = vec[index];
            } else if (std::holds_alternative<std::vector<bool>>(vecVariant)) {
                const auto& vec = std::get<std::vector<bool>>(vecVariant);
                vpi_value.format = vpiIntVal;
                vpi_value.value.integer = vec[index] ? 1 : 0;
            } else {
                std::cerr << "DPI Warning: Unknown vector type for array: " << full_array_name << std::endl;
                break;
            }
            // Set the value for the current element
            vpi_put_value(elem_handle, &vpi_value, NULL, vpiNoDelay);
            index++;
        }
    }
}

// Main DPI functions exported to SystemVerilog

extern "C" void sv_randomizer_init(const char* json_file_path, int enable_debug) {
    dpiDebug = (enable_debug != 0);
    
    if (dpiDebug) {
        std::cout << "DPI: Initializing randomizer with JSON file: " << json_file_path << std::endl;
        setDebugMode(true);
    }
    
    // Override the default JSON file path if provided
    if (json_file_path && strlen(json_file_path) > 0) {
        // This would require modifying the JSON_FILE_PATH or making it configurable
        if (dpiDebug) {
            std::cout << "DPI: Note - JSON file path override not implemented, using default: " 
                      << JSON_FILE_PATH << std::endl;
        }
    }
    
    initialize();
    
    if (dpiDebug) {
        std::cout << "DPI: Randomizer initialization " 
                  << (initialized ? "successful" : "failed") << std::endl;
    }
}

extern "C" int getRandom(const char* signal_path, uint32_t seed) {
    if (!initialized) {
        initialize();
    }

    if (!initialized) {
        std::cerr << "DPI Error: System not initialized, cannot process randomization request" << std::endl;
        return 0; // Return failure
    }

    if (dpiDebug) {
        std::cout << "DPI: Randomizing object at " << signal_path << " with seed " << seed << std::endl;
    }

    // Get the type of the signal
    std::string signal_type = getSignalTypeName(signal_path);
    if (signal_type.empty()) {
        std::cerr << "DPI Error: Cannot determine type for signal: " << signal_path << std::endl;
        return 0;
    }

    if (dpiDebug) {
        std::cout << "DPI: Detected signal type: " << signal_type << std::endl;
    }

    // Check if the type exists in our parsed data
    auto it = parsedData.classTypes.find(signal_type);
    if (it == parsedData.classTypes.end()) {
        std::cerr << "DPI Error: Signal type '" << signal_type 
                  << "' not found in parsed data" << std::endl;
        return 0;
    }

    const ClassType& classType = it->second;

    // Check if the class has randomizable properties
    if (!hasRandomizableProperties(classType)) {
        if (dpiDebug) {
            std::cout << "DPI Warning: No randomizable properties found for type: " 
                      << signal_type << std::endl;
        }
        return 0;
    }

    if (dpiDebug) {
        auto counts = countRandomizableProperties(classType);
        std::cout << "DPI: Type " << signal_type << " has " << counts.getTotalVars() 
                  << " randomizable variables (" << counts.totalElements 
                  << " total elements)" << std::endl;
    }
    
    // Perform randomization
    RandomizationResult result = randomizeClass(signal_type, classType, parsedData.enumTypes, parsedData.globalVars, seed);

    if (result.success) {
        if (dpiDebug) {
            std::cout << "DPI: Randomization successful, applying " 
                      << result.values.size() << " values" << std::endl;
        }
        
        applyRandomizedValues(signal_type, signal_path, result);
        return 1; // Return success
    } else {
        std::cerr << "DPI Error: Randomization failed for " << signal_path 
                  << " (type: " << signal_type << "): " << result.error << std::endl;
        return 0; // Return failure
    }
}

extern "C" void resetRandom(const char* class_name) {
    if (!initialized) {
        std::cerr << "DPI Error: System not initialized, cannot reset randomizer" << std::endl;
        return;
    }

    if (dpiDebug) {
        std::cout << "DPI: Resetting randomizer for class: " << class_name << std::endl;
    }
    
    resetClassRandomization(std::string(class_name));
}

extern "C" void randomizerCleanup() {
    if (dpiDebug) {
        std::cout << "DPI: Cleaning up randomizer" << std::endl;
        // printSolverInfo();
    }
    
    cleanupSolver();

    initialized = false;
    
    if (dpiDebug) {
        std::cout << "DPI: Cleanup completed" << std::endl;
    }
}

extern "C" void sv_set_debug_mode(int enable) {
    dpiDebug = (enable != 0);
    setDebugMode(dpiDebug);
    
    if (dpiDebug) {
        std::cout << "DPI: Debug mode enabled" << std::endl;
    }
}

extern "C" int sv_get_randomizable_count(const char* class_name) {
    if (!initialized) {
        initialize();
    }

    if (!initialized) {
        return -1;
    }

    auto it = parsedData.classTypes.find(class_name);
    if (it == parsedData.classTypes.end()) {
        return -1;
    }

    auto counts = countRandomizableProperties(it->second);
    return counts.getTotalVars();
}

extern "C" int sv_has_constraints(const char* class_name) {
    if (!initialized) {
        initialize();
    }

    if (!initialized) {
        return -1;
    }

    auto it = parsedData.classTypes.find(class_name);
    if (it == parsedData.classTypes.end()) {
        return -1;
    }

    return it->second.constraintBlocks.empty() ? 0 : 1;
}

extern "C" void sv_print_class_info(const char* class_name) {
    if (!initialized) {
        initialize();
    }

    if (!initialized) {
        std::cout << "DPI Error: System not initialized" << std::endl;
        return;
    }

    auto it = parsedData.classTypes.find(class_name);
    if (it == parsedData.classTypes.end()) {
        std::cout << "DPI Error: Class '" << class_name << "' not found" << std::endl;
        return;
    }

    std::cout << "=== Class Information: " << class_name << " ===" << std::endl;
    auto counts = countRandomizableProperties(it->second);
    std::cout << "Total randomizable variables: " << counts.getTotalVars() << std::endl;
    std::cout << "  Integer vars: " << counts.integerVars << std::endl;
    std::cout << "  Float vars: " << counts.floatVars << std::endl;
    std::cout << "  Boolean vars: " << counts.booleanVars << std::endl;
    
    std::cout << "Constraint blocks: " << it->second.constraintBlocks.size() << std::endl;
    for (const auto& block : it->second.constraintBlocks) {
        std::cout << "  '" << block.name << "': " << block.constraints.size() 
                  << " constraints" << std::endl;
    }
}