#ifndef SVMODEL_H
#define SVMODEL_H

#include "constraints.h"
#include <map>
#include <string>
#include <vector>

extern bool debugMode;
extern bool gistMode;

// Template helper to get the appropriate Gecode relation type based on operator
template<typename VarType>
struct RelationTypeTraits;

template<>
struct RelationTypeTraits<Gecode::IntVar> {
    using type = Gecode::IntRelType;
};

template<>
struct RelationTypeTraits<Gecode::FloatVar> {
    using type = Gecode::FloatRelType;
};

template<>
struct RelationTypeTraits<Gecode::BoolVar> {
    using type = Gecode::IntRelType;
};


template<typename VarType>
struct VarValueType; // forward declaration

template<>
struct VarValueType<Gecode::IntVar> {
    using type = int;
};

template<>
struct VarValueType<Gecode::FloatVar> {
    using type = double;
};

template<>
struct VarValueType<Gecode::BoolVar> {
    using type = int;
};

// Gecode model for SystemVerilog randomization
class SVModel : public Gecode::Space {
public:
    // Enum types and global variables
    std::map<std::string, EnumType> enumTypes;
    std::map<std::string, Gecode::IntVar> globalIntVars;    // TODO: remove
    std::map<std::string, Gecode::FloatVar> globalFloatVars;
    std::map<std::string, Gecode::BoolVar> globalBoolVars;
    std::map<std::string, Variable> globalVarInfo;

    // Integer variables (for integer, byte, shortint types)
    std::map<std::string, Gecode::IntVar> intVars;
    std::map<std::string, Gecode::IntVarArray> intArrayVars;
    
    // Float variables (for real, shortreal types)
    std::map<std::string, Gecode::FloatVar> floatVars;
    std::map<std::string, Gecode::FloatVarArray> floatArrayVars;
    
    // Boolean variables (for bit types)
    std::map<std::string, Gecode::BoolVar> boolVars;
    std::map<std::string, Gecode::BoolVarArray> boolArrayVars;
    
    // Internal variables for function results and intermediate calculations
    std::map<std::string, Gecode::IntVar> internalIntVars;
    std::map<std::string, Gecode::FloatVar> internalFloatVars;
    std::map<std::string, Gecode::BoolVar> internalBoolVars;

    // Store metadata about dynamic arrays
    std::map<std::string, int> dynamicArrayMaxSizes;
    
    // Store property information for reference
    std::map<std::string, Variable> varInfo;
    
    // Constructor
    SVModel(const std::vector<Variable>& properties,
            const std::vector<std::unique_ptr<Constraint>>& constraints,
            const std::map<std::string, EnumType>& enums,
            const std::map<std::string, Variable>& globals,
            uint32_t seed = 0);
    
    // Copy constructor (needed for Gecode's search engine)
    SVModel(SVModel& other);
    
    // Copy method for Gecode
    virtual Gecode::Space* copy() override;
    
    // Check if model is consistent
    bool isConsistent() const;
    
    // Extract solution
    RandomizationResult extractSolution() const;
    
    // Debug methods
    void debugConstraints() const;
    
    // Public constraint application methods (called by Constraint::apply())
    void applyBinaryConstraint(const BinaryConstraint& constraint);
    void applyUnaryConstraint(const UnaryConstraint& constraint);
    void applyInsideConstraint(const InsideConstraint& constraint);
    void applyForeachConstraint(const ForeachConstraint& constraint);
    void applyUniquenessConstraint(const UniquenessConstraint& constraint);
    void applyDistConstraint(const DistConstraint& constraint);
    
    // Helper methods for variable lookup (used by constraint application)
    Gecode::IntVar* findIntVar(const std::string& varName);
    Gecode::FloatVar* findFloatVar(const std::string& varName);
    Gecode::BoolVar* findBoolVar(const std::string& varName);
    
    // Get effective size of dynamic array
    int getDynamicArraySize(const std::string& arrayName) const;
    
    // Check if array element is valid
    bool isDynamicArrayElementValid(const std::string& arrayName, int index) const;

private:
    Gecode::Rnd rnd;
    
    // Counter for generating unique variable names for function results
    static int functionResultCounter;
    
    std::map<std::string, VariableValue> evaluationContext;

    // Distribution constraint data
    struct DistributionData {
        std::vector<int> values;
        std::vector<double> weights;
        std::vector<std::pair<int, int>> ranges;  // For range values
        std::vector<double> rangeWeights;
        bool hasRanges = false;
    };
    
    std::map<std::string, DistributionData> distributionConstraints;
    
    // Custom brancher for distribution constraints
    class DistBrancher : public Gecode::Brancher {
    private:
        Gecode::ViewArray<Gecode::Int::IntView> vars;
        std::vector<DistributionData> distributions;
        std::vector<std::string> varNames;
        Gecode::Rnd& sharedRnd;

        static int sampleFromDistribution(const DistributionData& dist, Gecode::Rnd& rnd);
        
    public:
        DistBrancher(Gecode::Home home, 
                    const std::vector<Gecode::IntVar>& variables,
                    const std::vector<DistributionData>& dists,
                    const std::vector<std::string>& names,
                    Gecode::Rnd& rnd);
        
        DistBrancher(Gecode::Space& home, DistBrancher& b);
        
        virtual Gecode::Actor* copy(Gecode::Space& home) override;
        virtual bool status(const Gecode::Space& home) const override;
        virtual Gecode::Choice* choice(Gecode::Space& home) override;
        virtual Gecode::Choice* choice(const Gecode::Space& home, Gecode::Archive& e) override;
        virtual Gecode::ExecStatus commit(Gecode::Space& home, const Gecode::Choice& c, unsigned int a) override;
        virtual void print(const Gecode::Space& home, const Gecode::Choice& c, unsigned int a, std::ostream& o) const override;
    };
    
    class DistChoice : public Gecode::Choice {
    public:
        int var;
        int value;
        
        DistChoice(const DistBrancher& b, int v, int val) : Choice(b, 2), var(v), value(val) {}
        
        virtual void archive(Gecode::Archive& e) const override {
            Choice::archive(e);
            e << var << value;
        }
    };
    private:
        void setupDistributionBranching();

        template<typename VarType>
        void updateVariables(std::map<std::string, VarType>& targetVars, const std::map<std::string, VarType>& sourceVars);

        template<typename VarType>
        bool checkVariables(const std::map<std::string, VarType>& vars, const std::string& typeName) const;

        template<typename VarArrayType>
        bool checkArrayVariables(const std::map<std::string, VarArrayType>& arrays, const std::string& typeName) const;

        template<typename VarType, typename VarArrayType>
        VarType* findVariable(
            std::map<std::string, VarType>& vars,
            std::map<std::string, VarType>& internalVars,
            std::map<std::string, VarArrayType>& arrayVars,
            const std::string& varName);

        Gecode::IntVarArgs collectSizeVariables();

        template<typename VarType, typename VarArgs>
        void collectRandVariables(const std::map<std::string, VarType>& vars, VarArgs& args);

        template<typename VarArrayType, typename VarArgs>
        void collectRandArrays(const std::map<std::string, VarArrayType>& arrays, VarArgs& args);

        // Variable creation methods
        void createVariableForProperty(const Variable& prop, const std::vector<std::unique_ptr<Constraint>>& constraints);
        void createScalarVariable(const Variable& prop);
        void createArrayVariable(const Variable& prop, std::size_t arrayPos, const std::vector<std::unique_ptr<Constraint>>& constraints);
        void createGlobalVariables(const std::map<std::string, Variable>& globals);
        void createEnumVariables(const std::map<std::string, EnumType>& enums);
        
        // Solution extraction helpers
        template<typename VarType, typename ExtractFunc>
        bool extractScalarVariables(
            const std::map<std::string, VarType>& vars,
            RandomizationResult& result,
            const std::string& typeName,
            ExtractFunc extractValue) const;
        
        template<typename VarArrayType, typename ExtractFunc>
        bool extractArrayVariables(
            const std::map<std::string, VarArrayType>& arrays,
            RandomizationResult& result,
            const std::string& typeName,
            ExtractFunc extractValue) const;
        
        template<typename VarArrayType, typename ExtractFunc>
        bool extractFixedArray(
            const std::string& name,
            const VarArrayType& arr,
            RandomizationResult& result,
            const std::string& typeName,
            ExtractFunc extractValue) const;
        
        template<typename VarArrayType, typename ExtractFunc>
        bool extractDynamicArray(
            const std::string& name,
            const VarArrayType& arr,
            RandomizationResult& result,
            const std::string& typeName,
            ExtractFunc extractValue) const;

        // Comparison constraint helpers
        void applyComparisonConstraint(const BinaryConstraint& constraint);
        void applyBooleanConstraint(const BinaryConstraint& constraint);
        
        // Type-specific constraint application
        void applyVariableConstantConstraint(const std::string& var, VariableType varType, 
                                            const std::string& op, const VariableValue& value);
        
        void applyVariableVariableConstraint(const std::string& var1, VariableType type1,
                                            const std::string& op, 
                                            const std::string& var2, VariableType type2);

        template<typename VarType>
        static typename RelationTypeTraits<VarType>::type
        getRelationType(const std::string& op);
        
        // Unified constraint application using templates
        template<typename VarType, typename ValueType>
        void applyVariableConstantConstraintImpl(const std::string& var, const std::string& op, 
                                                ValueType value);
        
        template<typename VarType>
        void applyVariableVariableConstraintImpl(const std::string& var1, const std::string& op, 
                                                const std::string& var2);
        
        template<typename VarType, typename VarArrayType>
        void applyInsideConstraintImpl(const std::string& varName, bool isArrayElement,
                                    const std::string& baseArrayName, int arrayIndex,
                                    const std::vector<std::unique_ptr<ExpressionValue>>& rangeValues);

        // Foreach constraint helpers
        void applyForeachBody(const Constraint& body, const std::string& loopVar, 
                            int loopValue, const std::string& arrayName, VariableType arrayType);
        std::unique_ptr<Constraint> substituteConstraint(const Constraint& constraint, 
                                                        const std::string& loopVar,
                                                        int loopValue, 
                                                        const std::string& arrayName);
        void applySubstitutedBinaryConstraint(const BinaryConstraint& constraint, const std::string& loopVar, 
                                            int loopValue, const std::string& arrayName, VariableType arrayType);
        void applySubstitutedUnaryConstraint(const UnaryConstraint& constraint, const std::string& loopVar,
                                            int loopValue, const std::string& arrayName, VariableType arrayType);
        void applySubstitutedInsideConstraint(const InsideConstraint& constraint, const std::string& loopVar,
                                            int loopValue, const std::string& arrayName, VariableType arrayType);
        void applySubstitutedDistConstraint(const DistConstraint& constraint, const std::string& loopVar,
                                            int loopValue, const std::string& arrayName, VariableType arrayType);

        // Helper metods for negation
        static Gecode::IntRelType negateIntRelType(Gecode::IntRelType irt);
        static Gecode::FloatRelType negateFloatRelType(Gecode::FloatRelType frt);

    public:
        // Expression evaluation helper structures
        struct EvaluatedValue {
            VariableType type = VariableType::INTEGER;
            bool isConstant = false;
            VariableValue constantValue;
            std::string variableName;
            bool isValid = false;
            
            EvaluatedValue() = default;
            EvaluatedValue(int value) : type(VariableType::INTEGER), isConstant(true), 
                                    constantValue(value), isValid(true) {}
            EvaluatedValue(double value) : type(VariableType::FLOAT), isConstant(true),
                                        constantValue(value), isValid(true) {}
            EvaluatedValue(bool value) : type(VariableType::BOOLEAN), isConstant(true),
                                        constantValue(value), isValid(true) {}
            EvaluatedValue(const std::string& varName, VariableType varType = VariableType::INTEGER) 
                : type(varType), isConstant(false), variableName(varName), isValid(true) {}
        };
        
        // Expression evaluation methods
        EvaluatedValue evaluateExpression( const ExpressionValue* expr, const std::map<std::string, VariableValue>* context = nullptr);
        EvaluatedValue evaluateAsGecodeVariable(const ExpressionValue* expr, const std::map<std::string, VariableValue>* context);
        EvaluatedValue evaluateBinaryAsGecode(const BinaryOperation* binOp, const std::map<std::string, VariableValue>* context);
        EvaluatedValue evaluateUnaryAsGecode(const UnaryOperation* unOp, const std::map<std::string, VariableValue>* context);
        EvaluatedValue evaluateFunctionAsGecode(const FunctionCall* funcCall, const std::map<std::string, VariableValue>* context);
        EvaluatedValue evaluateSumFunction(const FunctionCall* call, const std::map<std::string, VariableValue>* context);
        EvaluatedValue evaluateSizeFunction(const FunctionCall* call, const std::map<std::string, VariableValue>* context);
        EvaluatedValue evaluateWithLoopSubstitution(const ExpressionValue* expr, const std::string& loopVar, int loopValue);
        EvaluatedValue evaluateConstraint(const Constraint& constraint);
        EvaluatedValue createArithmeticVariable(const EvaluatedValue& leftVal, const std::string& op, const EvaluatedValue& rightVal);

    private:
        template<typename VarType>
        EvaluatedValue createArithmeticVariableImpl(const EvaluatedValue& leftVal, const std::string& op, 
                                                    const EvaluatedValue& rightVal, VariableType resultType);

        template<typename VarType>
        VarType getOrCreateVar(const EvaluatedValue& val);

        Gecode::BoolVar getOperandAsReified(const ExpressionValue* operand, const Constraint* constraint);
        
        // Helper methods
        std::string invertComparisonOperator(const std::string& op);
        bool evaluateConstantComparison(const VariableValue& left, const std::string& op, const VariableValue& right);
        void setupRandomBranching();
        std::pair<int, int> parseRange(const std::string& range, int arraySize);
        std::pair<std::string, int> parseArrayElementName(const std::string& elementName);
        
        // Dynamic array helpers
        int determineDynamicArraySize(const std::string& arrayName, const std::vector<std::unique_ptr<Constraint>>& constraints);
        int searchForSizeConstraints(const std::string& arrayName, int defaultSize, bool& foundConstraint, const std::vector<std::unique_ptr<Constraint>>& constraints);
        int analyzeSizeConstraint(const std::string& arrayName, const Constraint& constraint);
        int analyzeBinaryConstraintForSize(const std::string& arrayName, const BinaryConstraint& constraint);
        int analyzeInsideConstraintForSize(const std::string& arrayName, const InsideConstraint& constraint);
        bool isSizeFunctionCall(const ExpressionValue* expr, const std::string& arrayName);
        int extractIntegerValue(const ExpressionValue* expr);
        void addDynamicArrayConstraints(const std::string& arrayName, int maxSize);
        void constrainUnusedElements(const std::string& arrayName, int maxSize);

        // Build evaluation context from initializers
        void buildEvaluationContext();

        // Try to evaluate expression to a constant using context
        VariableValue tryEvaluateToConstant(const ExpressionValue* expr,
                                            const std::map<std::string, VariableValue>* customContext = nullptr);
};

class SVSolver {
private:
    struct SolverState {
        std::unique_ptr<Gecode::RBS<SVModel, Gecode::DFS>> search;
        std::vector<Variable> properties;
        std::vector<std::unique_ptr<Constraint>> constraints;
        std::map<std::string, EnumType> enums;
        std::map<std::string, Variable> globals;
        uint32_t seed;
        bool isInitialized;

        SolverState() : isInitialized(false) {}
    };

    std::map<std::string, SolverState> solverStates;

public:
    bool initializeSolver(const std::string& className, 
                          const std::vector<Variable>& properties,
                          const std::vector<std::unique_ptr<Constraint>>& constraints,
                          const std::map<std::string, EnumType>& enums,
                          const std::map<std::string, Variable>& globals,
                          uint32_t seed = 0);
    
    RandomizationResult getNextSolution(const std::string& className);
    void resetSolver(const std::string& className);
    void clearAll();
    bool isInitialized(const std::string& className) const;
    size_t getNumInitializedSolvers() const;
    void printSolverStats() const;
};

// Utility functions
std::vector<Variable> extractPropertiesFromClass(const ClassType& classType);
std::vector<std::unique_ptr<Constraint>> extractConstraintsFromClass(const ClassType& classType);

#endif // SVMODEL_H