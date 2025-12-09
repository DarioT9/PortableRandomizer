#include "svmodel.h"
#include <iostream>

SVSolver* g_solver = nullptr;

void initializeGlobalSolver() {
    if (!g_solver) {
        g_solver = new SVSolver();
        if (debugMode) {
            std::cout << "Global solver initialized" << std::endl;
        }
    }
}

RandomizationResult randomizeClass(
    const std::string& className,
    const ClassType& classType,
    const std::map<std::string, EnumType>& enums,
    const std::map<std::string, Variable>& globals,
    uint32_t seed) {
    
    initializeGlobalSolver();

    auto properties = extractPropertiesFromClass(classType);
    auto constraints = extractConstraintsFromClass(classType);

    if (debugMode) {
        std::cout << "\n=== Randomizing class: " << className << " ===" << std::endl;
        std::cout << "Properties to randomize: " << properties.size() << std::endl;
        std::cout << "Constraints to apply: " << constraints.size() << std::endl;
    }

    if (!g_solver->isInitialized(className)) {
        // Try to initialize the specific solver for this class
        if (!g_solver->initializeSolver(className, properties, constraints, enums, globals, seed)) {
            RandomizationResult result;
            result.success = false;
            result.error = "Failed to initialize solver for class: " + className;
            return result;
        }
    }

    RandomizationResult result = g_solver->getNextSolution(className);
    
    if (debugMode) {
        if (result.success) {
            std::cout << "Randomization successful for class: " << className << std::endl;
        } else {
            std::cout << "Randomization failed for class: " << className << std::endl;
        }
    }
    
    return result;
}

void resetClassRandomization(const std::string& className) {
    if (g_solver) {
        g_solver->resetSolver(className);
    }
}

void cleanupSolver() {
    if (g_solver) {
        delete g_solver;
        g_solver = nullptr;
    }
}

bool hasRandomizableProperties(const ClassType& classType) {
    for (const auto& [name, prop] : classType.properties) {
        if (prop.randMode == "Rand" || prop.randMode == "RandC") {
            return true;
        }
    }
    return false;
}

RandomizablePropertyCounts countRandomizableProperties(const ClassType& classType) {
    RandomizablePropertyCounts counts;
    
    for (const auto& [name, prop] : classType.properties) {
        if (prop.randMode == "Rand" || prop.randMode == "RandC") {
            bool isArray = prop.typeName.find("$[") != std::string::npos;
            
            if (isArray) {
                int arraySize = 1;
                std::size_t arrayPos = prop.typeName.find("$[");
                if (arrayPos != std::string::npos) {
                    std::string arraySpec = prop.typeName.substr(arrayPos);
                    if (arraySpec.compare(0, 4, "$[0:") == 0) {
                        size_t endPos = arraySpec.find(']');
                        if (endPos != std::string::npos) {
                            try {
                                std::string sizeStr = arraySpec.substr(4, endPos - 4);
                                arraySize = std::stoi(sizeStr) + 1;
                            } catch (const std::exception&) {}
                        }
                    }
                }
                
                switch (prop.variableType) {
                    case VariableType::INTEGER:
                        counts.integerArrays++;
                        counts.totalElements += arraySize;
                        break;
                    case VariableType::FLOAT:
                        counts.floatArrays++;
                        counts.totalElements += arraySize;
                        break;
                    case VariableType::BOOLEAN:
                        counts.booleanArrays++;
                        counts.totalElements += arraySize;
                        break;
                }
            } else {
                switch (prop.variableType) {
                    case VariableType::INTEGER:
                        counts.integerVars++;
                        counts.totalElements++;
                        break;
                    case VariableType::FLOAT:
                        counts.floatVars++;
                        counts.totalElements++;
                        break;
                    case VariableType::BOOLEAN:
                        counts.booleanVars++;
                        counts.totalElements++;
                        break;
                }
            }
        }
    }
    
    return counts;
}