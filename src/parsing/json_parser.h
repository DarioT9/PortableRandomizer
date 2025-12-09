#ifndef JSON_PARSER_H
#define JSON_PARSER_H

#include "constraints.h"
#include <nlohmann/json.hpp>
#include <string>
#include <vector>
#include <memory>

// Main parsing function
ParsedData parseJsonFile(const std::string& filePath);

// Print parsed data for debugging
void printParsedData(const ParsedData& data);

// Expression value parsing
std::unique_ptr<ExpressionValue> parseValue(const nlohmann::json& node);

// Constraint parsing
std::unique_ptr<Constraint> parseConstraint(const nlohmann::json& constraintJson);
std::unique_ptr<Constraint> parseUnaryConstraint(const nlohmann::json& exprNode);
std::unique_ptr<Constraint> parseBinaryConstraint(const nlohmann::json& exprNode);
std::unique_ptr<Constraint> parseInsideConstraint(const nlohmann::json& exprNode);
std::unique_ptr<Constraint> parseDistConstraint(const nlohmann::json& exprNode);

ConstraintBlock parseConstraintBlock(const nlohmann::json& blockJson);

// Class and variable parsing
Variable parseVariable(const nlohmann::json& varJson, const std::string& className = "");
void parseClass(const nlohmann::json& classJson, ParsedData& result);

// Enum parsing
EnumType parseEnum(const nlohmann::json& enumJson);
// EnumMember parseEnumMember(const nlohmann::json& memberJson, int& currentValue);
int parseEnumValue(const std::string& valueStr);

// JSON navigation helpers
std::vector<nlohmann::json> findClasses(const nlohmann::json& rootJson);
void findModuleName(const nlohmann::json& rootJson, std::string& moduleName);
std::vector<nlohmann::json> findEnums(const nlohmann::json& rootJson);
std::vector<nlohmann::json> findGlobalVariables(const nlohmann::json& rootJson);

// Detailed printing functions
void printExpressionValue(const ExpressionValue& value);
void printConstraint(const Constraint& constraint, int indent = 0);
void printConstraints(const std::vector<std::unique_ptr<Constraint>>& constraints);
void detailedClassPrint(const ClassType& ct);

#endif // JSON_PARSER_H