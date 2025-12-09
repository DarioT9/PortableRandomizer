#include "core/constraints.h"
#include "solver/svmodel.h"
#include "parsing/json_parser.h"
#include <iostream>
#include <cstring>
#include <map>
#include <vector>

#ifndef JSON_FILE_PATH
#define JSON_FILE_PATH "error"
#endif

bool initialized = false;
bool hexFormat = !true;
bool gistMode = false;
int numOfIterations = 1;
ParsedData parsedData;

void initialize() {
    std::string inputFile = JSON_FILE_PATH;
    if (inputFile == "error") {
        std::cerr << "Error: JSON_FILE_PATH not defined or invalid\n";
        return;
    }
    
    try {
        parsedData = parseJsonFile(inputFile);
        initialized = true;
        std::cout << "Successfully parsed " << parsedData.classTypes.size() << " class(es)\n";
    } catch (const std::exception& e) {
        std::cerr << "Error initializing: " << e.what() << "\n";
        return;
    }
}

void displayResults(const RandomizationResult& result, const ClassType& classType) {
    std::cout << "Generated " << result.values.size() << " values:";
    
    std::map<std::string, std::vector<std::pair<std::string, VariableValue>>> typeGroups;
    std::map<std::string, int> dynamicArraySizes;

    for (const auto& [arrayName, sizeValuePtr] : result.array_sizes) {
        if (sizeValuePtr) {
            const VariableValue& sizeValue = *sizeValuePtr;
            if (sizeValue.isInteger()) {
                dynamicArraySizes[arrayName] = sizeValue.asInteger();
                std::cout << " (detected size for dynamic array " << arrayName << ": " 
                          << sizeValue.asInteger() << ")";
            }
        }
    }
            
    
    // Group variables by type
    for (const auto& [varName, value] : result.values) {
        std::string type = value.isInteger() ? "Integer" : 
                          value.isFloat() ? "Float" : 
                          value.isBoolean() ? "Boolean" : "Unknown";

        // Check if this is an enum-typed variable
        auto propIt = classType.properties.find(varName);
        if (propIt != classType.properties.end()) {
            const std::string& typeName = propIt->second.typeName;
            
            // Check if this type is an enum
            auto enumIt = parsedData.enumTypes.find(typeName);
            if (enumIt != parsedData.enumTypes.end() && value.isInteger()) {
                // This is an enum value - show both integer and enum name
                std::string enumName = enumIt->second.getName(value.asInteger());
                if (!enumName.empty()) {
                    type = "Enum(" + typeName + ")";
                }
            }
        }
        
        typeGroups[type].push_back({varName, value});
    }
    
    // Display results
    for (const auto& [type, vars] : typeGroups) {
        std::cout << "  " << type << " variables: " << std::endl;
        for (const auto& [varName, value] : vars) {
            if (type.find("Enum(") == 0) {
                std::string enumTypeName = type.substr(5, type.length() - 6); // Extract type name
                auto enumIt = parsedData.enumTypes.find(enumTypeName);
                if (enumIt != parsedData.enumTypes.end() && value.isInteger()) {
                    std::string enumName = enumIt->second.getName(value.asInteger());
                    if (!enumName.empty()) {
                        std::cout << enumName << "(" << value.asInteger() << ")";
                    } else {
                        std::cout << value.toString();
                    }
                } else {
                    if (!hexFormat || !value.isInteger()) {
                        std::cout << "  " << varName << " = " << value.toString() << std::endl;
                    } else {
                        std::stringstream ss;
                        ss << "0x" << std::hex << std::uppercase << value.asInteger();
                        std::cout << "  " << varName << " = " << ss.str() << std::endl;
                    }
                }
            } else {
                if (!hexFormat || !value.isInteger()) {
                    std::cout << "  " << varName << " = " << value.toString() << std::endl;
                } else {
                    std::stringstream ss;
                    ss << "0x" << std::hex << std::uppercase << value.asInteger();
                    std::cout << "  " << varName << " = " << ss.str() << std::endl;
                }
            }
            
            if (varName.find('[') == std::string::npos) {
                std::string arrayName = varName;
                if (dynamicArraySizes.count(arrayName)) {
                    std::cout << " (dynamic array size: " << dynamicArraySizes[arrayName] << ")";
                }
            }
        }
    }
    
    if (!dynamicArraySizes.empty()) {
        std::cout << "  Dynamic array sizes:";
        for (const auto& [arrayName, size] : dynamicArraySizes) {
            std::cout << "  " << arrayName << ".size() = " << size;
        }
    }
}

int main() {
    if (!initialized) {
        initialize();
        if (!initialized) {
            return 1;
        }
    }
    
    std::cout << "Parsed data for module: " << parsedData.moduleName << "\n";
    std::cout << "Number of classes: " << parsedData.classTypes.size() << "\n";
    std::cout << "Number of enums: " << parsedData.enumTypes.size() << "\n";
    std::cout << "Number of globals: " << parsedData.globalVars.size() << "\n";

    // Print enum information
    if (!parsedData.enumTypes.empty()) {
        std::cout << "\n--- Enum Types ---" << std::endl;
        for (const auto& [enumName, enumType] : parsedData.enumTypes) {
            std::cout << "Enum: " << enumName << " (base: " << enumType.baseType 
                      << ", range: [" << enumType.minValue << ".." << enumType.maxValue << "])" << std::endl;
            for (const auto& member : enumType.members) {
                std::cout << "  " << member.first << " = " << member.second;
                std::cout << std::endl;
            }
        }
    }

    // Print global variable information
    if (!parsedData.globalVars.empty()) {
        std::cout << "\n--- Global Variables ---" << std::endl;
        for (const auto& [varName, globalVar] : parsedData.globalVars) {
            std::cout << "Global: " << varName << " (" << globalVar.typeName << ")" << std::endl;
            if (globalVar.initializer) {
                std::cout << "  Initializer: " << globalVar.initializer->toString() << std::endl;
            }
            
            switch (globalVar.variableType) {
                case VariableType::INTEGER:
                    std::cout << "  Range: [" << globalVar.intRange.minValue 
                              << ".." << globalVar.intRange.maxValue << "]" << std::endl;
                    break;
                case VariableType::FLOAT:
                    std::cout << "  Range: [" << globalVar.floatRange.minValue 
                              << ".." << globalVar.floatRange.maxValue << "]" << std::endl;
                    break;
                case VariableType::BOOLEAN:
                    std::cout << "  Type: Boolean" << std::endl;
                    break;
            }
        }
    }


    int classesWithRandProps = 0;
    int totalRandProps = 0;
    
    for (const auto& [name, classType] : parsedData.classTypes) {
        std::cout << "\n--- Class: " << name << " ---" << std::endl;
        
        if (!hasRandomizableProperties(classType)) {
            std::cout << "WARNING: Class " << name << " has NO randomizable properties, skipping." << std::endl;
            continue;
        }
        
        classesWithRandProps++;
        auto counts = countRandomizableProperties(classType);
        totalRandProps += counts.getTotalVars();
        
        std::cout << "PASS: Class " << name << " has " << counts.getTotalVars() 
                  << " randomizable variables:" << std::endl;
        std::cout << "  - Integer vars: " << counts.integerVars << std::endl;
        std::cout << "  - Float vars: " << counts.floatVars << std::endl;
        std::cout << "  - Boolean vars: " << counts.booleanVars << std::endl;
        std::cout << "  - Integer arrays: " << counts.integerArrays << std::endl;
        std::cout << "  - Float arrays: " << counts.floatArrays << std::endl;
        std::cout << "  - Boolean arrays: " << counts.booleanArrays << std::endl;
        std::cout << "  - Total elements: " << counts.totalElements << std::endl;
        
        for (const auto& [propName, prop] : classType.properties) {
            if (prop.randMode == "Rand" || prop.randMode == "RandC") {
                std::cout << "    - " << propName << " (" << prop.typeName << ")" << std::endl;
                switch (prop.variableType) {
                    case VariableType::INTEGER:
                        std::cout << "      Range: [" << prop.intRange.minValue 
                                  << ".." << prop.intRange.maxValue << "]" << std::endl;
                        break;
                    case VariableType::FLOAT:
                        std::cout << "      Range: [" << prop.floatRange.minValue 
                                  << ".." << prop.floatRange.maxValue << "]" << std::endl;
                        break;
                    case VariableType::BOOLEAN:
                        std::cout << "      Type: Boolean" << std::endl;
                        break;
                }
            }
        }
        
        int totalConstraints = 0;
        for (const auto& block : classType.constraintBlocks) {
            totalConstraints += block.constraints.size();
        }
        std::cout << "  - Constraint blocks: " << classType.constraintBlocks.size() 
                  << " (total constraints: " << totalConstraints << ")" << std::endl;
        
        if (totalConstraints > 0) {
            for (const auto& block : classType.constraintBlocks) {
                std::cout << "    Block: " << (block.name.empty() ? "(unnamed)" : block.name) << std::endl;
                for (size_t i = 0; i < block.constraints.size(); i++) {
                    std::cout << "      " << (i+1) << ". " << block.constraints[i]->toString() << std::endl;
                }
            }
        }
    }
    
    std::cout << "Classes with randomizable properties: " << classesWithRandProps 
              << "/" << parsedData.classTypes.size() << std::endl;
    std::cout << "Total randomizable variables: " << totalRandProps << std::endl;
    
    if (classesWithRandProps == 0) {
        std::cout << "ERROR: No classes have randomizable properties!" << std::endl;
        std::cout << "Make sure your SystemVerilog classes have 'rand' or 'randc' variables." << std::endl;
        return 1;
    }
    
    int successCount = 0;
    int failCount = 0;
    
    for (const auto& [name, classType] : parsedData.classTypes) {
        if (!hasRandomizableProperties(classType)) {
            continue;
        }
        
        std::cout << "\nTesting class: " << name;
        
        try {
            for (int attempt = 1; attempt <=  numOfIterations; attempt++) {
                std::cout << "\n" << attempt << "/" << numOfIterations << ": ";
                
                uint32_t seed = 12345 + attempt * 1000;
                RandomizationResult result = randomizeClass(name, classType, parsedData.enumTypes, parsedData.globalVars, seed);

                if (!result.success) {
                    std::cout << "    FAILED: " << result.error << std::endl;
                    failCount++;
                    break;
                }

                displayResults(result, classType);
                successCount++;
            }
        } catch (const std::exception& e) {
            std::cout << "    EXCEPTION: " << e.what() << std::endl;
            failCount++;
        }
    }
    
    std::cout << "\n=== FINAL RESULTS ===" << std::endl;
    std::cout << "Successful randomizations: " << successCount << std::endl;
    std::cout << "Failed randomizations: " << failCount << std::endl;
    
    if (failCount == 0) {
        std::cout << "PASSED! Not working correctly." << std::endl;
    } else {
        std::cout << "Some randomizations failed. Check the output above for details." << std::endl;
    }
    
    cleanupSolver();
    return (failCount == 0) ? 0 : 1;
}