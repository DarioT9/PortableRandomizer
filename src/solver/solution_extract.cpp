#include "svmodel.h"
#include <iostream>

RandomizationResult SVModel::extractSolution() const {
    RandomizationResult result;
    result.success = true;
    
    // Define extractors once
    auto intExtract = [](const Gecode::IntVar& v) { return VariableValue(v.val()); };
    // For float, use median value as representative, because Gecode FloatVar is an interval
    auto floatExtract = [](const Gecode::FloatVar& v) { return VariableValue(v.val().med()); };
    auto boolExtract = [](const Gecode::BoolVar& v) { return VariableValue(v.val() != 0); };
    
    // Extract all scalars
    if (!extractScalarVariables(intVars, result, "Integer", intExtract)) return result;
    if (!extractScalarVariables(floatVars, result, "Float", floatExtract)) return result;
    if (!extractScalarVariables(boolVars, result, "Boolean", boolExtract)) return result;
    
    // Extract all arrays
    if (!extractArrayVariables(intArrayVars, result, "Integer", intExtract)) return result;
    if (!extractArrayVariables(floatArrayVars, result, "Float", floatExtract)) return result;
    if (!extractArrayVariables(boolArrayVars, result, "Boolean", boolExtract)) return result;
    
    return result;
}

// Template: Extract scalar variables of any type
template<typename VarType, typename ExtractFunc>
bool SVModel::extractScalarVariables(
    const std::map<std::string, VarType>& vars,
    RandomizationResult& result,
    const std::string& typeName,
    ExtractFunc extractValue) const {
    
    for (const auto& [name, var] : vars) {
        if (!var.assigned()) {
            result.success = false;
            result.error = typeName + " variable " + name + " not assigned";
            if (debugMode) {
                std::cout << "ERROR: " << typeName << " variable " << name << " not assigned" << std::endl;
                // Only IntVar and BoolVar have min/max/size for debug output
                if constexpr (std::is_same_v<VarType, Gecode::IntVar> || 
                              std::is_same_v<VarType, Gecode::BoolVar>) {
                    std::cout << "  Domain: [" << var.min() << ".." << var.max() 
                              << "], size: " << var.size() << std::endl;
                }
            }
            return false;
        }
        
        // Special handling for size variables (only for IntVar)
        if constexpr (std::is_same_v<VarType, Gecode::IntVar>) {
            if (name.find("_size") != std::string::npos) {
                std::string arrayName = name.substr(0, name.find("_size"));
                if (dynamicArrayMaxSizes.count(arrayName)) {
                    result.values[arrayName + ".size()"] = extractValue(var);
                    result.array_sizes[arrayName] = &result.values[arrayName + ".size()"];
                    continue;
                }
            }
        }
        
        result.values[name] = extractValue(var);
    }
    
    return true;
}

// Template: Extract array variables of any type
template<typename VarArrayType, typename ExtractFunc>
bool SVModel::extractArrayVariables(
    const std::map<std::string, VarArrayType>& arrays,
    RandomizationResult& result,
    const std::string& typeName,
    ExtractFunc extractValue) const {
    
    for (const auto& [name, arr] : arrays) {
        // Skip validity masks
        if (name.find("_valid") != std::string::npos) {
            continue;
        }
        
        // Check if dynamic array
        if (dynamicArrayMaxSizes.count(name)) {
            if (!extractDynamicArray(name, arr, result, typeName, extractValue)) {
                return false;
            }
        } else {
            if (!extractFixedArray(name, arr, result, typeName, extractValue)) {
                return false;
            }
        }
    }
    
    return true;
}

// Template: Extract fixed-size array
template<typename VarArrayType, typename ExtractFunc>
bool SVModel::extractFixedArray(
    const std::string& name,
    const VarArrayType& arr,
    RandomizationResult& result,
    const std::string& typeName,
    ExtractFunc extractValue) const {
    
    for (int i = 0; i < arr.size(); i++) {
        if (!arr[i].assigned()) {
            result.success = false;
            result.error = typeName + " array element " + name + "[" + std::to_string(i) + "] not assigned";
            return false;
        }
        result.values[name + "[" + std::to_string(i) + "]"] = extractValue(arr[i]);
    }
    
    return true;
}

// Template: Extract dynamic array
template<typename VarArrayType, typename ExtractFunc>
bool SVModel::extractDynamicArray(
    const std::string& name,
    const VarArrayType& arr,
    RandomizationResult& result,
    const std::string& typeName,
    ExtractFunc extractValue) const {
    
    std::string sizeName = name + "_size";
    
    if (!intVars.count(sizeName) || !intVars.at(sizeName).assigned()) {
        if (debugMode) {
            std::cout << "WARNING: Dynamic array " << name << " size not determined" << std::endl;
        }
        return true;  // Not an error, just skip
    }
    
    int validSize = intVars.at(sizeName).val();
    
    if (debugMode) {
        std::cout << "EXTRACT DEBUG: " << typeName << " array " << name << std::endl;
        std::cout << "  Size variable (" << sizeName << ") = " << validSize << std::endl;
        std::cout << "  Will extract indices [0.." << (validSize-1) << "]" << std::endl;
        std::cout << "  Array capacity: " << arr.size() << std::endl;
    }
    
    for (int i = 0; i < validSize && i < arr.size(); i++) {
        if (!arr[i].assigned()) {
            result.success = false;
            result.error = "Dynamic " + typeName + " array element " + name + "[" + 
                          std::to_string(i) + "] not assigned";
            return false;
        }
        
        result.values[name + "[" + std::to_string(i) + "]"] = extractValue(arr[i]);
        
        if (debugMode) {
            std::cout << "    Extracted: " << name << "[" << i << "] = " 
                      << result.values[name + "[" + std::to_string(i) + "]"].toString() << std::endl;
        }
    }
    
    if (debugMode && validSize < arr.size()) {
        std::cout << "  Skipping indices [" << validSize << ".." << (arr.size()-1) 
                  << "] (unused elements)" << std::endl;
    }
    
    return true;
}

void SVModel::debugConstraints() const {
    if (!debugMode) return;
    std::cout << "\n=== Debug: Current Variable Domains ===" << std::endl;
    
    // Debug integer variables
    for (const auto& [name, var] : intVars) {
        std::cout << "Integer " << name << ": ";
        if (var.assigned()) {
            std::cout << "assigned to " << var.val();
        } else {
            std::cout << "domain [" << var.min() << ".." << var.max() << "]";
            if (var.size() < 20) {
                std::cout << " = {";
                bool first = true;
                for (Gecode::IntVarValues vals(var); vals(); ++vals) {
                    if (!first) std::cout << ", ";
                    std::cout << vals.val();
                    first = false;
                }
                std::cout << "}";
            }
        }
        std::cout << std::endl;
    }
    
    // Debug float variables
    for (const auto& [name, var] : floatVars) {
        std::cout << "Float " << name << ": ";
        if (var.assigned()) {
            std::cout << "assigned to " << var.val();
        } else {
            std::cout << "domain [" << var.min() << ".." << var.max() << "]";
        }
        std::cout << std::endl;
    }
    
    // Debug boolean variables
    for (const auto& [name, var] : boolVars) {
        std::cout << "Boolean " << name << ": ";
        if (var.assigned()) {
            std::cout << "assigned to " << (var.val() ? "true" : "false");
        } else {
            std::cout << "domain [" << var.min() << ".." << var.max() << "]";
        }
        std::cout << std::endl;
    }
    
    // Debug integer array variables
    for (const auto& [name, arr] : intArrayVars) {
        std::cout << "Integer Array " << name << " [size=" << arr.size() << "]: ";
        bool allAssigned = true;
        for (int i = 0; i < arr.size(); i++) {
            if (!arr[i].assigned()) {
                allAssigned = false;
                break;
            }
        }
        if (allAssigned) {
            std::cout << "{";
            for (int i = 0; i < arr.size(); i++) {
                if (i > 0) std::cout << ", ";
                std::cout << arr[i].val();
            }
            std::cout << "}";
        } else {
            std::cout << "not fully assigned";
        }
        std::cout << std::endl;
    }

    // Debug float array variables
    for (const auto& [name, arr] : floatArrayVars) {
        std::cout << "Float Array " << name << " [size=" << arr.size() << "]: ";
        bool allAssigned = true;
        for (int i = 0; i < arr.size(); i++) {
            if (!arr[i].assigned()) {
                allAssigned = false;
                break;
            }
        }
        if (allAssigned) {
            std::cout << "{";
            for (int i = 0; i < arr.size(); i++) {
                if (i > 0) std::cout << ", ";
                std::cout << arr[i].val();
            }
            std::cout << "}";
        } else {
            std::cout << "not fully assigned";
        }
        std::cout << std::endl;
    }

    // Debug boolean array variables
    for (const auto& [name, arr] : boolArrayVars) {
        std::cout << "Boolean Array " << name << " [size=" << arr.size() << "]: ";
        bool allAssigned = true;
        for (int i = 0; i < arr.size(); i++) {
            if (!arr[i].assigned()) {
                allAssigned = false;
                break;
            }
        }
        if (allAssigned) {
            std::cout << "{";
            for (int i = 0; i < arr.size(); i++) {
                if (i > 0) std::cout << ", ";
                std::cout << arr[i].val();
            }
            std::cout << "}";
        } else {
            std::cout << "not fully assigned";
        }
        std::cout << std::endl;
    }    
}