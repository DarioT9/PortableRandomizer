#include "svmodel.h"
#include <iostream>

bool SVSolver::initializeSolver(const std::string& className, 
                                const std::vector<Variable>& properties,
                                const std::vector<std::unique_ptr<Constraint>>& constraints,
                                const std::map<std::string, EnumType>& enums,
                                const std::map<std::string, Variable>& globals,
                                uint32_t seed) {
    if (debugMode) {
        std::cout << "\n=== Initializing solver for class: " << className << " with seed: " << seed << " ===" << std::endl;
    }

    auto& state = solverStates[className];

    if (state.isInitialized && state.seed == seed) {
        if (debugMode) {
            std::cout << "Solver already initialized for class: " << className << std::endl;
        }
        return true;
    }

    if (state.isInitialized) {
        state.search.reset();
        if (debugMode) {
            std::cout << "Resetting solver state for class: " << className << std::endl;
        }
    }

    try {

        state.enums = enums;
        state.globals = globals;

        // Only clone constraints on initial call
        if (state.constraints.empty()) {
            for (const auto& constraint : constraints) {
                if (constraint) {
                    state.constraints.push_back(constraint->clone());
                }
            }
        }

        SVModel* model = new SVModel(properties, state.constraints, state.enums, state.globals, seed);

        bool hasRandVars = !model->intVars.empty() || !model->floatVars.empty() || 
                          !model->boolVars.empty() || !model->intArrayVars.empty() || 
                          !model->floatArrayVars.empty() || !model->boolArrayVars.empty();

        if (!hasRandVars) {
            delete model;
            if (debugMode) {
                std::cout << "No rand variables found in class: " << className << std::endl;
            }
            return false;
        }

        if (!model->isConsistent()) {
            delete model;
            if (debugMode) {
                std::cout << "Model is inconsistent for class: " << className << std::endl;
            }
            return false;
        }

        if (debugMode) {
            model->debugConstraints();
        }

        Gecode::Search::Options opts;
        opts.cutoff = Gecode::Search::Cutoff::geometric(100, 1.5);

        state.search = std::make_unique<Gecode::RBS<SVModel, Gecode::DFS>>(model, opts);
        state.properties = properties;
        state.seed = seed;
        state.isInitialized = true;

        if (debugMode) {
            std::cout << "Solver initialized successfully for class: " << className << std::endl;
        }
        
        return true;

    } catch (const std::exception& e) {
        if (debugMode) {
            std::cout << "Error initializing solver for class: " << className << " - " << e.what() << std::endl;
        }
        return false;
    }
}

RandomizationResult SVSolver::getNextSolution(const std::string& className) {
    RandomizationResult result;

    auto it = solverStates.find(className);
    if (it == solverStates.end() || !it->second.isInitialized) {
        result.success = false;
        result.error = "Solver not initialized for class: " + className;
        return result;
    }

    auto& state = it->second;

    try {
        if (SVModel* solution = state.search->next()) {
            result = solution->extractSolution();
            delete solution;

            if (debugMode) {
                std::cout << "Found solution for class: " << className << std::endl;
            }
        } else {
            result.success = false;
            result.error = "No more solutions found for class: " + className;
            if (debugMode) {
                std::cout << "No more solutions for class: " << className << std::endl;
            }
        }
    } catch (const std::exception& e) {
        result.success = false;
        result.error = std::string("Search error for class: ") + className + " - " + e.what();
        if (debugMode) {
            std::cout << "Search error for class: " << className << " - " << e.what() << std::endl;
        }
    }

    return result;
}

void SVSolver::resetSolver(const std::string& className) {
    auto it = solverStates.find(className);
    if (it != solverStates.end() && it->second.isInitialized) {
        if (debugMode) {
            std::cout << "Resetting solver state for class: " << className << std::endl;
        }
        
        auto& state = it->second;

        state.search.reset();
        state.isInitialized = false;

        initializeSolver(className, state.properties, state.constraints, state.enums, state.globals, state.seed);
    }
}

bool SVSolver::isInitialized(const std::string& className) const {
    auto it = solverStates.find(className);
    return it != solverStates.end() && it->second.isInitialized;
}

std::vector<Variable> extractPropertiesFromClass(const ClassType& classType) {
    std::vector<Variable> properties;
    for (const auto& [name, prop] : classType.properties) {
        properties.push_back(prop);
    }
    return properties;
}

std::vector<std::unique_ptr<Constraint>> extractConstraintsFromClass(const ClassType& classType) {
    std::vector<std::unique_ptr<Constraint>> allConstraints;
    for (const auto& block : classType.constraintBlocks) {
        for (const auto& constraint : block.constraints) {
            if (constraint) {
                allConstraints.push_back(constraint->clone());
            }
        }
    }
    return allConstraints;
}