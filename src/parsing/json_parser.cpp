#include "json_parser.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <cctype>
#include <regex>

using json = nlohmann::json;

static bool debug = !true;

// Global enumTypes variable
std::map<std::string, EnumType> enumTypes;

// Forward declaration for recursive parsing
std::unique_ptr<Constraint> parseConstraint(const json& exprNode);

std::unique_ptr<ExpressionValue> parseValue(const json& node) {
    if (!node.is_object()) {
        return nullptr;
    }
    
    std::string kind = node.value("kind", "");
    
    if (kind == "IntegerLiteral" || kind == "EnumValue") {
        try {
            std::string valueStr = node.at("value").get<std::string>();
            int base = 10;
            std::string digits = valueStr;

            size_t quotePos = valueStr.find('\'');
            if (quotePos != std::string::npos && quotePos + 1 < valueStr.size()) {
                char baseChar = std::tolower(valueStr[quotePos + 1]);
                switch (baseChar) {
                    case 'b': base = 2; break;
                    case 'o': base = 8; break;
                    case 'd': base = 10; break;
                    case 'h': base = 16; break;
                    default: throw std::runtime_error("Unknown base specifier");
                }
                digits = valueStr.substr(quotePos + 2);
            }


            unsigned long long ullValue = std::stoull(digits, nullptr, base);
            int32_t intValue = static_cast<int32_t>(ullValue);
            return makeIntegerValue(intValue);
        } catch (const std::exception&) {
            return nullptr;
        }
    }
    
    if (kind == "RealLiteral") {
        try {
            double value = node.at("value").get<double>();
            return makeFloatValue(value);
        } catch (const std::exception&) {
            return nullptr;
        }
    }
    
    if (kind == "ValueRange") {
        try {
            auto leftVal = parseValue(node.at("left"));
            auto rightVal = parseValue(node.at("right"));
            if (leftVal && rightVal) {
                return makeValueRange(std::move(leftVal), std::move(rightVal));
            }
        } catch (const std::exception&) {
            return nullptr;
        }
    }
    
    if (kind == "NamedValue") {
        try {
            std::string symbol = node.at("symbol").get<std::string>();
            size_t spacePos = symbol.find(' ');
            if (spacePos != std::string::npos) {
                std::string name = symbol.substr(spacePos + 1);
                uint64_t addr = 0;
                try {
                    addr = std::stoull(symbol.substr(0, spacePos));
                } catch (const std::exception&) {
                    // Address parsing failed, continue with name only
                }

                std::string typeStr = node.at("type").get<std::string>();
                if (typeStr.find(" ") != std::string::npos) {
                    typeStr = typeStr.substr(typeStr.find(" ") + 1);
                    // Look in enums for base type
                    if (enumTypes.find(typeStr) != enumTypes.end() && enumTypes.at(typeStr).hasValue(name)) {
                        int val = enumTypes.at(typeStr).getValue(name);
                        return makeIntegerValue(val);
                    }
                }

                return makeVariableReference(name, addr);
            }
            return makeVariableReference(symbol);
        } catch (const std::exception&) {
            return nullptr;
        }
    }
    
    if (kind == "Conversion") {
        try {
            std::string type = node.at("type").get<std::string>();
            size_t spacePos = type.find(' ');

            if (spacePos != std::string::npos) {
                type = type.substr(spacePos + 1);
            }

            if (node.at("operand").at("kind").get<std::string>() != "StringLiteral") {
                return parseValue(node.at("operand"));
            }
            std::string strValue = node.at("operand").at("literal").get<std::string>();

            // Look in enums for base type
            if (enumTypes.find(type) != enumTypes.end() && enumTypes.at(type).hasValue(strValue)) {
                int val = enumTypes.at(type).getValue(strValue);
                return makeIntegerValue(val);
            }

        } catch (const std::exception&) {
            return nullptr;
        }
    }
    
    if (kind == "Concatenation") {
        try {
            const auto& operands = node.at("operands");
            if (!operands.is_array()) return nullptr;
            
            std::vector<std::unique_ptr<ExpressionValue>> operandValues;
            for (const auto& operand : operands) {
                auto operandValue = parseValue(operand);
                if (operandValue) {
                    operandValues.push_back(std::move(operandValue));
                }
            }
            return std::make_unique<Concatenation>(std::move(operandValues));
        } catch (const std::exception&) {
            return nullptr;
        }
    }
    
    if (kind == "UnaryOp") {
        try {
            std::string op = node.at("op").get<std::string>();
            auto operandValue = parseValue(node.at("operand"));
            if (!operandValue) return nullptr;

            // Handle simple negation of literals
            if (op == "Minus") {
                auto* intVal = dynamic_cast<IntegerValue*>(operandValue.get());
                if (intVal) {
                    return makeIntegerValue(-intVal->getValue());
                }

                auto* floatVal = dynamic_cast<FloatValue*>(operandValue.get());
                if (floatVal) {
                    return makeFloatValue(-floatVal->getValue());
                }
            }
            
            return makeUnaryOperation(op, std::move(operandValue));
        } catch (const std::exception&) {
            return nullptr;
        }
    }
    
    if (kind == "BinaryOp") {
        try {
            std::string op = node.at("op").get<std::string>();
            auto leftValue = parseValue(node.at("left"));
            auto rightValue = parseValue(node.at("right"));

            if (leftValue && rightValue) {
                return makeBinaryOperation(op, std::move(leftValue), std::move(rightValue));
            }
        } catch (const std::exception&) {
            return nullptr;
        }
    }
    
    if (kind == "ElementSelect") {
        try {
            auto arrayVal = parseValue(node.at("value"));
            auto indexVal = parseValue(node.at("selector"));

            if (arrayVal && indexVal) {
                return std::make_unique<ArrayElementReference>(std::move(arrayVal), std::move(indexVal));
            }
        } catch (const std::exception&) {
            return nullptr;
        }
    }
    
    if (kind == "Call") {
        try {
            std::string funcName = node.at("subroutine").get<std::string>();
            std::vector<std::unique_ptr<ExpressionValue>> args;
            
            if (node.contains("arguments") && node["arguments"].is_array()) {
                for (const auto& arg : node["arguments"]) {
                    auto argVal = parseValue(arg);
                    if (argVal) {
                        args.push_back(std::move(argVal));
                    }
                }
            }
            
            if (node.contains("iterVar") && node.contains("iterExpr")) {
                try {
                    std::string iterVarName = node.at("iterVar").at("name").get<std::string>();
                    auto iterExprVal = parseValue(node.at("iterExpr"));
                    
                    if (iterExprVal && !iterVarName.empty()) {
                        return std::make_unique<FunctionCall>(funcName, std::move(args), iterVarName, std::move(iterExprVal));
                    }
                } catch (const std::exception&) {
                    if (debug) {
                        std::cout << "        Warning: Failed to parse iterator for function call: " << funcName << std::endl;
                    }
                }
            }
            
            return std::make_unique<FunctionCall>(funcName, std::move(args));
        } catch (const std::exception&) {
            return nullptr;
        }
    }
    
    return nullptr;
}

std::unique_ptr<Constraint> parseUnaryConstraint(const json& exprNode) {
    std::string op = exprNode.value("op", "");
    auto constraint = std::make_unique<UnaryConstraint>(op);
    
    try {
        const auto& operandNode = exprNode.at("operand");
        
        auto operandValue = parseValue(operandNode);
        if (operandValue) {
            constraint->setOperand(std::move(operandValue));
        } else {
            constraint->setOperandConstraint(parseConstraint(operandNode));
        }
    } catch (const std::exception&) {
        // Operand is missing, constraint is incomplete
    }
    
    return constraint;
}

std::unique_ptr<Constraint> parseBinaryConstraint(const json& exprNode) {
    std::string op = exprNode.value("op", "");
    auto constraint = std::make_unique<BinaryConstraint>(op);
    
    try {
        const auto& leftNode = exprNode.at("left");
        auto leftValue = parseValue(leftNode);
        // Try to parse as simple value first, if it fails, parse as constraint
        if (leftValue) {
            constraint->setLeftOperand(std::move(leftValue));
        } else {
            constraint->setLeftConstraint(parseConstraint(leftNode));
        }
    } catch (const std::exception&) {
        // Left operand missing
    }
    
    try {
        const auto& rightNode = exprNode.at("right");
        auto rightValue = parseValue(rightNode);
        if (rightValue) {
            constraint->setRightOperand(std::move(rightValue));
        } else {
            constraint->setRightConstraint(parseConstraint(rightNode));
        }
    } catch (const std::exception&) {
        // Right operand missing
    }
    
    return constraint;
}

std::unique_ptr<Constraint> parseInsideConstraint(const json& exprNode) {
    auto constraint = std::make_unique<InsideConstraint>();
    
    try {
        auto leftValue = parseValue(exprNode.at("left"));
        if (leftValue) {
            constraint->setVariable(std::move(leftValue));
        }
    } catch (const std::exception&) {
        // Variable missing
    }
    
    try {
        const auto& rangeList = exprNode.at("rangeList");
        if (rangeList.is_array()) {
            for (const auto& rangeItem : rangeList) {
                auto rangeValue = parseValue(rangeItem);
                if (rangeValue) {
                    constraint->addRangeValue(std::move(rangeValue));
                }
            }
        }
    } catch (const std::exception&) {
        // Range list missing
    }
    
    return constraint;
}

std::unique_ptr<Constraint> parseDistConstraint(const json& exprNode) {
    auto constraint = std::make_unique<DistConstraint>();
    
    try {
        auto leftValue = parseValue(exprNode.at("left"));
        if (leftValue) {
            constraint->setVariable(std::move(leftValue));
        }
    } catch (const std::exception&) {
        // Variable missing
    }
    
    try {
        const auto& items = exprNode.at("items");
        if (items.is_array()) {
            for (const auto& item : items) {
                std::string kind = item.value("kind", "");
                bool isPerRange = (kind == "PerRange");

                auto value = parseValue(item.at("value"));
                auto weight = parseValue(item.at("weight"));

                if (value && weight) {
                    constraint->addItem(std::move(value), std::move(weight), isPerRange);
                }
            }
        }
    } catch (const std::exception&) {
        // Items missing
    }
    
    return constraint;
}

std::unique_ptr<Constraint> parseConstraint(const json& constraintJson) {
    if (!constraintJson.is_object()) {
        return nullptr;
    }
    
    std::string kind = constraintJson.value("kind", "");
    bool isSoft = constraintJson.value("isSoft", false);
    
    std::unique_ptr<Constraint> constraint;
    
    // Direct constraint expressions (from constraint.expr)
    if (kind == "UnaryOp") {
        constraint = parseUnaryConstraint(constraintJson);
    } else if (kind == "BinaryOp") {
        constraint = parseBinaryConstraint(constraintJson);
    } else if (kind == "Inside") {
        constraint = parseInsideConstraint(constraintJson);
    } else if (kind == "Dist") {
        constraint = parseDistConstraint(constraintJson);
    }
    // Wrapper constraint types
    else if (kind == "Expression") {
        try {
            constraint = parseConstraint(constraintJson.at("expr"));
        } catch (const std::exception&) {
            // Expression field missing or invalid
        }
    } else if (kind == "Uniqueness") {
        constraint = std::make_unique<UniquenessConstraint>();
        
        try {
            const auto& items = constraintJson.at("items");
            if (items.is_array()) {
                for (const auto& item : items) {
                    auto val = parseValue(item);
                    if (val) {
                        static_cast<UniquenessConstraint*>(constraint.get())->addItem(std::move(val));
                    }
                }
            }
        } catch (const std::exception&) {
            // Items field missing
        }
    } else if (kind == "Foreach") {
        constraint = std::make_unique<ForeachConstraint>();
        auto foreachConstraint = static_cast<ForeachConstraint*>(constraint.get());
        
        try {
            auto val = parseValue(constraintJson.at("arrayRef"));
            if (val) {
                foreachConstraint->setArrayRef(std::move(val));
            }
        } catch (const std::exception&) {
            // Array reference missing
        }
        
        try {
            const auto& loopDims = constraintJson.at("loopDims");
            if (loopDims.is_array()) {
                for (const auto& dim : loopDims) {
                    try {
                        std::string varName = dim.at("var").at("name").get<std::string>();
                        std::string range = dim.at("range").get<std::string>();
                        foreachConstraint->addLoopVar(varName);
                        foreachConstraint->addLoopDimension(varName, range);
                    } catch (const std::exception&) {
                        // Dimension is malformed, skip it
                    }
                }
            }
        } catch (const std::exception&) {
            // Loop dimensions missing
        }
        
        // Handle the body
        try {
            const auto& body = constraintJson.at("body");
            std::string bodyKind = body.value("kind", "");
            
            if (bodyKind == "List") {
                const auto& bodyList = body.at("list");
                if (bodyList.is_array()) {
                    for (const auto& bodyItem : bodyList) {
                        auto bodyConstraint = parseConstraint(bodyItem);
                        if (bodyConstraint) {
                            foreachConstraint->addBodyConstraint(std::move(bodyConstraint));
                        }
                    }
                }
            } else {
                // Single constraint
                auto bodyConstraint = parseConstraint(body);
                if (bodyConstraint) {
                    foreachConstraint->addBodyConstraint(std::move(bodyConstraint));
                }
            }
        } catch (const std::exception&) {
            // Body missing
        }
    }
    
    if (constraint) {
        constraint->setSoft(isSoft);
    }
    
    return constraint;
}

ConstraintBlock parseConstraintBlock(const json& blockJson) {
    ConstraintBlock block;
    
    block.name = blockJson.value("name", "");
    block.kind = blockJson.value("kind", "");
    block.addr = blockJson.value("addr", 0ULL);
    
    try {
        const auto& constraintsList = blockJson.at("constraints").at("list");
        if (constraintsList.is_array()) {
            for (const auto& constraintJson : constraintsList) {
                auto constraint = parseConstraint(constraintJson);
                if (constraint) {
                    block.constraints.push_back(std::move(constraint));
                }
            }
        }
    } catch (const std::exception& e) {
        throw std::runtime_error("parseConstraintBlock: " + std::string(e.what()));
    }
    
    return block;
}

// Helper trim functions
static inline std::string trim(const std::string &s) {
    size_t start = 0;
    while (start < s.size() && std::isspace((unsigned char)s[start])) ++start;
    
    size_t end = s.size();
    while (end > start && std::isspace((unsigned char)s[end-1])) --end;
    
    return s.substr(start, end - start);
}

// Parse integer from token like "32'sd0", "2'd1", "-10", or "0"
// Extracts the last integer found in the string
static bool parseIntFromToken(const std::string &token, int &out) {
    std::regex re(R"(([+-]?\d+))");
    auto begin = std::sregex_iterator(token.begin(), token.end(), re);
    auto end = std::sregex_iterator();
    
    if (begin == end) return false;
    
    // Find last match
    std::sregex_iterator last = begin;
    for (auto it = begin; it != end; ++it) {
        last = it;
    }
    
    try {
        out = std::stoi((*last).str());
        return true;
    } catch (...) {
        return false;
    }
}

EnumType parseEnum(const nlohmann::json& enumJson) {
    EnumType enumType;

    enumType.name = enumJson.value("name", "");
    enumType.addr = enumJson.value("addr", 0ULL);
    enumType.baseType = "int";  // Default base type for enums

    // NEW FORMAT: EnumType with members array
    // Example: {"kind": "EnumType", "members": [...], "baseType": "int"}
    if (enumJson.contains("members") && enumJson["members"].is_array()) {
        // Override baseType if explicitly provided
        if (enumJson.contains("baseType")) {
            enumType.baseType = enumJson.value("baseType", "int");
        }
        
        for (const auto& member : enumJson["members"]) {
            if (!member.is_object()) continue;
            if (member.value("kind", "") != "EnumValue") continue;
            
            std::string name = trim(member.value("name", ""));
            if (name.empty()) continue;
            
            // Try to get value from multiple possible fields
            std::string valueStr;
            if (member.contains("value") && member["value"].is_string()) {
                valueStr = member.value("value", "");
            } else if (member.contains("initializer") && member["initializer"].is_object()) {
                const auto &init = member["initializer"];
                valueStr = init.value("value", init.value("constant", ""));
            }
            
            if (!valueStr.empty()) {
                int val;
                if (parseIntFromToken(valueStr, val)) {
                    enumType.members[name] = val;
                }
            }
        }
    }
    // OLD FORMAT: TypeAlias with target string
    // Example: {"kind": "TypeAlias", "target": "enum{RED=32'sd0,GREEN=32'sd1}color_t"}
    else {
        std::string target = enumJson.value("target", "");
        size_t enumStart = target.find("enum{");
        
        if (enumStart != std::string::npos) {
            size_t enumEnd = target.find('}', enumStart);
            
            if (enumEnd != std::string::npos) {
                // Extract members substring between { and }
                std::string membersStr = target.substr(enumStart + 5, enumEnd - enumStart - 5);
                
                // Parse comma-separated members
                std::istringstream ss(membersStr);
                std::string memberToken;
                
                while (std::getline(ss, memberToken, ',')) {
                    memberToken = trim(memberToken);
                    if (memberToken.empty()) continue;
                    
                    size_t equalPos = memberToken.find('=');
                    if (equalPos == std::string::npos) continue;
                    
                    std::string name = trim(memberToken.substr(0, equalPos));
                    std::string valueStr = trim(memberToken.substr(equalPos + 1));
                    
                    if (name.empty()) continue;
                    
                    int val;
                    if (parseIntFromToken(valueStr, val)) {
                        enumType.members[name] = val;
                    }
                }
            }
        }
    }

    // Calculate min/max values from members
    if (!enumType.members.empty()) {
        auto it = enumType.members.begin();
        enumType.minValue = it->second;
        enumType.maxValue = it->second;
        ++it;
        
        for (; it != enumType.members.end(); ++it) {
            enumType.minValue = std::min(enumType.minValue, it->second);
            enumType.maxValue = std::max(enumType.maxValue, it->second);
        }
    } else {
        // No members found - set safe defaults to avoid empty domain
        std::cerr << "WARNING: Enum " << enumType.name << " has no members!" << std::endl;
        enumType.minValue = 0;
        enumType.maxValue = 0;
    }

    return enumType;
}

std::vector<nlohmann::json> findEnums(const nlohmann::json& rootJson) {
    std::vector<nlohmann::json> enums;
    
    try {
        const auto& design = rootJson.at("design");
        const auto& designMembers = design.at("members");
        
        for (const auto& member : designMembers) {
            if (member.contains("members") && member["members"].is_array()) {
                for (const auto& subMember : member["members"]) {
                    if (subMember.value("kind", "") == "EnumType") {
                        enums.push_back(subMember);
                    }
                    // support for older version of slang
                    else if (subMember.value("kind", "") == "TypeAlias") {
                        // Check if target contains "enum{"
                        std::string target = subMember.value("target", "");
                        if (target.find("enum{") != std::string::npos) {
                            enums.push_back(subMember);
                        }
                    }
                        
                }
            }
        }
    } catch (const std::exception& e) {
        throw std::runtime_error("findEnums: " + std::string(e.what()));
    }
    
    return enums;
}

std::vector<nlohmann::json> findGlobalVariables(const nlohmann::json& rootJson) {
    std::vector<nlohmann::json> globalVars;
    
    try {
        const auto& design = rootJson.at("design");
        const auto& designMembers = design.at("members");
        
        for (const auto& member : designMembers) {
            if (member.contains("members") && member["members"].is_array()) {
                for (const auto& subMember : member["members"]) {
                    if (subMember.value("kind", "") == "Variable") {
                        globalVars.push_back(subMember);
                    }
                }
            }
        }
    } catch (const nlohmann::json::out_of_range& e) {
        throw std::runtime_error("Required field not found: " + std::string(e.what()));
    }
    
    return globalVars;
}

Variable parseVariable(const json& varJson, const std::string& className) {
    Variable var;

    // Common fields for both global variables and properties
    var.name = varJson.value("name", "");
    var.typeName = varJson.value("type", "");
    var.addr = varJson.value("addr", 0ULL);
    var.className = className;  // Empty for global variables

    if (!className.empty()) {
        var.lifetime = varJson.value("lifetime", "");
        var.visibility = varJson.value("visibility", "");

        // Handle randomization mode for real variables
        if (randomizeAllReal && 
            (var.typeName.find("real") != std::string::npos || 
            var.typeName.find("shortreal") != std::string::npos)) {
            var.randMode = "Rand";
        } else {
            var.randMode = varJson.value("randMode", "None");
        }
    } else {
        var.randMode = "";
        var.lifetime = "";
        var.visibility = "";
    }

    // Initializer is optional
    if (varJson.contains("initializer")) {
        auto val = parseValue(varJson["initializer"]);
        if (val) {
            var.initializer = std::move(val);
        } else {
            throw std::runtime_error("parseVariable: failed to parse initializer for " + var.name);
        }
    }
    
    // Determine variable type and set appropriate ranges
    std::string typeStr = var.typeName;

    if (typeStr.find(" ") != std::string::npos) {
        typeStr = typeStr.substr(typeStr.find(" ") + 1);
    }

    // Look in enums for base type
    if (enumTypes.find(typeStr) != enumTypes.end()) {
        const EnumType& enumType = enumTypes.at(typeStr);
        var.setIntRange(enumType.minValue, enumType.maxValue);
    } else if (typeStr.find("byte") != std::string::npos) {
        var.setIntRange(-128, 127);
    } else if (typeStr.find("shortint") != std::string::npos) {
        var.setIntRange(-32768, 32767);
    } else if (typeStr.find("bit") != std::string::npos || typeStr.find("logic") != std::string::npos) {
        size_t openBracket = typeStr.find('[');
        size_t colon = typeStr.find(':');
        size_t closedBracket = typeStr.find(']');
        
        if (openBracket != std::string::npos && colon != std::string::npos && closedBracket != std::string::npos) {
            try {
                std::string start = typeStr.substr(openBracket + 1, colon - openBracket - 1);
                std::string end = typeStr.substr(colon + 1, closedBracket - colon - 1);
                
                int startBit = std::stoi(start);
                int endBit = std::stoi(end);
                int width = std::abs(endBit - startBit) + 1;
                
                if (width == 1) {
                    var.setBooleanType();
                } else {
                    // Multi-bit, treat as signed preserving bit-width (Gecode uses 32-bit ints)
                    if (width >= 32) {
                        // cannot represent more than 32 bits in Gecode int, use full int range
                        var.setIntRange(GECODE_MIN_INT, GECODE_MAX_INT);
                    } else {
                        // compute signed range: [-2^(w-1), 2^(w-1)-1]
                        int64_t half = 1LL << (width - 1); // use 64-bit to avoid overflow on shift
                        int32_t minVal = static_cast<int32_t>(-half);
                        int32_t maxVal = static_cast<int32_t>(half - 1);
                        var.setIntRange(minVal, maxVal);
                    }
                    
                    // Replace bit/logic type with int in the type name
                    if (closedBracket + 1 < typeStr.size()) {
                        var.typeName = "int" + typeStr.substr(closedBracket + 1);
                    } else {
                        var.typeName = "int";
                    }
                }
            } catch (const std::exception&) {
                // Malformed bit width, default to boolean
                var.setBooleanType();
            }
        } else {
            // Single bit without range specification
            var.setBooleanType();
        }
    } else if (typeStr.find("real") != std::string::npos || typeStr.find("shortreal") != std::string::npos) {
        var.setFloatRange(-std::numeric_limits<float>::max(), std::numeric_limits<float>::max());
    } else if (typeStr.find("int") != std::string::npos || typeStr.find("integer") != std::string::npos) {
        var.setIntRange(GECODE_MIN_INT, GECODE_MAX_INT);
    } else {
        // Default to integer for unknown types
        var.setIntRange(GECODE_MIN_INT, GECODE_MAX_INT);
    }
    
    return var;
}

void parseClass(const json& classJson, ParsedData& result) {
    std::string ctName = classJson.value("name", "");

    // Class already exists, parse only constraint blocks
    if (result.classTypes.find(ctName) != result.classTypes.end()) {
        ClassType& ct = result.classTypes[ctName];

        for (const auto& member : classJson.at("members")) {
            std::string memberKind = member.value("kind", "");
            
            if (memberKind == "ConstraintBlock") {
                ConstraintBlock block = parseConstraintBlock(member);
                ct.constraintBlocks.push_back(std::move(block));
            }
        }

        return;
    }
    ClassType ct;

    ct.name = ctName;
    ct.kind = classJson.value("kind", "");
    ct.addr = classJson.value("addr", 0ULL);
    ct.isAbstract = classJson.value("isAbstract", false);
    ct.isInterface = classJson.value("isInterface", false);
    ct.isFinal = classJson.value("isFinal", false);
    
    try {
        const auto& members = classJson.at("members");
        if (members.is_array()) {
            for (const auto& member : members) {
                std::string memberKind = member.value("kind", "");
                
                if (memberKind == "ClassProperty") {
                    try {
                        std::string propName = member.value("name", "");
                        Variable var = parseVariable(member, ct.name);
                        ct.properties[propName] = std::move(var);
                    } catch (const std::exception& e) {
                        if (debug) {
                            std::cout << "Warning: Failed to parse property: " << e.what() << std::endl;
                        }
                    }
                } else if (memberKind == "ConstraintBlock") {
                    ConstraintBlock block = parseConstraintBlock(member);
                    ct.constraintBlocks.push_back(std::move(block));
                }
            }
        }
    } catch (const std::exception& e) {
        throw std::runtime_error("parseClass: failed to parse members for class " + ct.name + ": " + e.what());
    }
    
    result.classTypes[ct.name] = std::move(ct);

}

std::vector<json> findClasses(const json& rootJson) {
    try {
        const auto& design = rootJson.at("design");
        const auto& designMembers = design.at("members");
        
        if (!designMembers.is_array()) {
            throw std::runtime_error("'design.members' is not an array");
        }
        
        std::vector<json> jsonClasses;
        for (const auto& member : designMembers) {
            if (member.contains("members") && member["members"].is_array()) {
                for (const auto& subMember : member["members"]) {
                    if (subMember.value("kind", "") == "ClassType") {
                        jsonClasses.push_back(subMember);
                    }
                }
            }
        }
        
        if (jsonClasses.empty()) {
            throw std::runtime_error("No classes found in JSON");
        }
        
        return jsonClasses;
    } catch (const json::out_of_range& e) {
        throw std::runtime_error("Required field not found: " + std::string(e.what()));
    }
}

void findModuleName(const json& rootJson, std::string& moduleName) {
    try {
        const auto& definitions = rootJson.at("definitions");
        
        for (const auto& def : definitions) {
            if (def.value("definitionKind", "") == "Module") {
                moduleName = def.value("name", "");
                return;
            }
        }
    } catch (const json::out_of_range&) {
        throw std::runtime_error("'definitions' field not found");
    }
}

void printConstraint(const Constraint& constraint, int indent) {
    std::string indentStr(indent * 2, ' ');
    std::cout << indentStr << constraint.toString();
    if (constraint.getSoft()) std::cout << " (soft)";
}

void printConstraints(const std::vector<std::unique_ptr<Constraint>>& constraints) {
    for (size_t i = 0; i < constraints.size(); i++) {
        std::cout << "    Constraint " << (i + 1) << ": ";
        if (constraints[i]) {
            printConstraint(*constraints[i], 0);
        }
        std::cout << "\n";
    }
}

void detailedClassPrint(const ClassType& ct) {
    std::cout << "=== CLASS INFORMATION ===\n";
    std::cout << "Name: " << ct.name << "\n";
    std::cout << "Type: " << ct.kind << "\n";
    std::cout << "Address: " << ct.addr << "\n";
    std::cout << "Abstract: " << std::boolalpha << ct.isAbstract << "\n";
    std::cout << "Interface: " << std::boolalpha << ct.isInterface << "\n";
    std::cout << "Final: " << std::boolalpha << ct.isFinal << "\n\n";
    
    std::cout << "=== PROPERTIES ===\n";
    for (const auto& [name, prop] : ct.properties) {
        std::cout << "Property: " << prop.name << "\n";
        std::cout << "  Type: " << prop.typeName << " (";
        
        switch (prop.variableType) {
            case VariableType::INTEGER: std::cout << "INTEGER"; break;
            case VariableType::BOOLEAN: std::cout << "BOOLEAN"; break;
            case VariableType::FLOAT: std::cout << "FLOAT"; break;
        }
        std::cout << ")\n";
        
        std::cout << "  RandMode: " << prop.randMode << "\n";
        std::cout << "  Lifetime: " << prop.lifetime << "\n";
        std::cout << "  Visibility: " << prop.visibility << "\n";
        std::cout << "  Address: " << prop.addr << "\n";
        
        if (prop.variableType == VariableType::INTEGER) {
            std::cout << "  Range: [" << prop.intRange.minValue << ", " << prop.intRange.maxValue << "]\n";
        } else if (prop.variableType == VariableType::FLOAT) {
            std::cout << "  Range: [" << prop.floatRange.minValue << ", " << prop.floatRange.maxValue << "]\n";
        }
        
        if (prop.initializer) {
            std::cout << "  Initializer: " << prop.initializer->toString() << "\n";
        }
        std::cout << "\n";
    }
    
    std::cout << "=== CONSTRAINT BLOCKS ===\n";
    for (const auto& block : ct.constraintBlocks) {
        std::cout << "Block: " << (block.name.empty() ? "(unnamed)" : block.name) << "\n";
        std::cout << "  Type: " << block.kind << "\n";
        std::cout << "  Address: " << block.addr << "\n";
        std::cout << "  Constraints:\n";
        printConstraints(block.constraints);
        std::cout << "\n";
    }
}

void printParsedData(const ParsedData& data) {
    std::cout << "=== MODULE ===\n";
    std::cout << "Name: " << data.moduleName << "\n\n";
    for (const auto& [name, ct] : data.classTypes) {
        detailedClassPrint(ct);
    }
}

ParsedData parseJsonFile(const std::string& filePath) {
    ParsedData result;
    
    std::ifstream file(filePath);
    if (!file) {
        throw std::runtime_error("Unable to open file: " + filePath);
    }
    
    json j;
    try {
        file >> j;
    } catch (const json::parse_error& e) {
        throw std::runtime_error("JSON parse error: " + std::string(e.what()));
    }
    
    try {
        findModuleName(j, result.moduleName);
        
        // Parse enums
        std::vector<json> enums = findEnums(j);
        enumTypes.clear(); // Clear any previous data
        for (const auto& enumJson : enums) {
            try {
                EnumType et = parseEnum(enumJson);
                enumTypes[et.name] = et; // Store in global variable
            } catch (const std::exception& e) {
                if (debug) {
                    std::cout << "Warning: Failed to parse enum: " << e.what() << std::endl;
                }
            }
        }
        
        // Parse global variables
        std::vector<json> globals = findGlobalVariables(j);
        for (const auto& globalJson : globals) {
            try {
                Variable gv = parseVariable(globalJson);
                result.globalVars[gv.name] = std::move(gv);
            } catch (const std::exception& e) {
                if (debug) {
                    std::cout << "Warning: Failed to parse global variable: " << e.what() << std::endl;
                }
            }
        }
        
        std::vector<json> classes = findClasses(j);
        for (const auto& classJson : classes) {
            try {
                parseClass(classJson, result);
            } catch (const std::exception& e) {
                if (debug) {
                    std::cout << "Warning: Failed to parse class: " << e.what() << std::endl;
                }
            }
        }
    } catch (const std::exception& e) {
        throw std::runtime_error("Error processing JSON structure: " + std::string(e.what()));
    }

    result.enumTypes = std::move(enumTypes);
    
    if (debug) {
        printParsedData(result);
    }
    return result;
}