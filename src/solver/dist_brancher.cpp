#include "svmodel.h"
#include <iostream>
#include <numeric>

SVModel::DistBrancher::DistBrancher(Gecode::Home home, 
                                   const std::vector<Gecode::IntVar>& variables,
                                   const std::vector<DistributionData>& dists,
                                   const std::vector<std::string>& names,
                                   Gecode::Rnd& rnd)
    : Brancher(home), vars(home, variables.size()), distributions(dists), varNames(names), sharedRnd(rnd) {

    for (size_t i = 0; i < variables.size(); i++) {
        vars[i] = variables[i];
    }
}

SVModel::DistBrancher::DistBrancher(Gecode::Space& home, DistBrancher& b)
    : Brancher(home, b), distributions(b.distributions), varNames(b.varNames), sharedRnd(b.sharedRnd) {
    vars.update(home, b.vars);
}

Gecode::Actor* SVModel::DistBrancher::copy(Gecode::Space& home) {
    return new (home) DistBrancher(home, *this);
}

bool SVModel::DistBrancher::status(const Gecode::Space& home) const {
    for (int i = 0; i < vars.size(); i++) {
        if (!vars[i].assigned()) {
            return true;
        }
    }
    return false;
}

Gecode::Choice* SVModel::DistBrancher::choice(Gecode::Space& home) {
    // Find first unassigned variable
    for (int i = 0; i < vars.size(); i++) {
        if (!vars[i].assigned()) {
            // Sample a value from the distribution
            int sampledValue = sampleFromDistribution(distributions[i], sharedRnd);
            
            // Ensure the sampled value is in the variable's domain
            if (vars[i].in(sampledValue)) {
                return new DistChoice(*this, i, sampledValue);
            } else {
                // Fallback to first value in domain if sampled value not valid
                Gecode::Int::ViewValues<Gecode::Int::IntView> vals(vars[i]);
                return new DistChoice(*this, i, vals.val());
            }
        }
    }
    return nullptr;
}

Gecode::Choice* SVModel::DistBrancher::choice(const Gecode::Space& home, Gecode::Archive& e) {
    int var, value;
    e >> var >> value;
    return new DistChoice(*this, var, value);
}

Gecode::ExecStatus SVModel::DistBrancher::commit(Gecode::Space& home, const Gecode::Choice& c, unsigned int a) {
    const DistChoice& dc = static_cast<const DistChoice&>(c);
    
    if (a == 0) {
        // Assign the variable to the chosen value
        return Gecode::me_failed(vars[dc.var].eq(home, dc.value)) ? 
               Gecode::ES_FAILED : Gecode::ES_OK;
    } else {
        // Remove the chosen value (for backtracking)
        return Gecode::me_failed(vars[dc.var].nq(home, dc.value)) ? 
               Gecode::ES_FAILED : Gecode::ES_OK;
    }
}

void SVModel::DistBrancher::print(const Gecode::Space& home, const Gecode::Choice& c, unsigned int a, std::ostream& o) const {
    const DistChoice& dc = static_cast<const DistChoice&>(c);
    if (a == 0) {
        o << varNames[dc.var] << " = " << dc.value;
    } else {
        o << varNames[dc.var] << " != " << dc.value;
    }
}

int SVModel::DistBrancher::sampleFromDistribution(const DistributionData& dist, Gecode::Rnd& rnd) {
    // Calculate total weight
    double totalWeight = 0.0;
    
    // Add weights from individual values
    totalWeight += std::accumulate(dist.weights.begin(), dist.weights.end(), 0.0);
    
    // Add weights from ranges
    for (size_t i = 0; i < dist.ranges.size(); i++) {
        int rangeSize = dist.ranges[i].second - dist.ranges[i].first + 1;
        totalWeight += dist.rangeWeights[i] * rangeSize;
    }
    
    if (totalWeight <= 0.0) {
        // Fallback: return first value or range start
        if (!dist.values.empty()) {
            return dist.values[0];
        } else if (!dist.ranges.empty()) {
            return dist.ranges[0].first;
        }
        return 0;
    }
    
    // Generate random number in [0, totalWeight)
    // Fix: Gecode::Rnd(n) returns a random number in [0, n)
    // We need to scale it to [0, totalWeight)
    constexpr unsigned int MAX_RND = 0xFFFFFFFF;
    double target = (static_cast<double>(rnd(MAX_RND)) / MAX_RND) * totalWeight;
    double current = 0.0;
    
    // Check individual values first
    for (size_t i = 0; i < dist.values.size(); i++) {
        current += dist.weights[i];
        if (target < current) {
            return dist.values[i];
        }
    }
    
    // Check ranges
    for (size_t i = 0; i < dist.ranges.size(); i++) {
        int rangeSize = dist.ranges[i].second - dist.ranges[i].first + 1;
        double rangeWeight = dist.rangeWeights[i] * rangeSize;
        
        if (target < current + rangeWeight) {
            // Select value within this range
            double relativePos = (target - current) / rangeWeight;
            int offset = static_cast<int>(relativePos * rangeSize);
            return dist.ranges[i].first + offset;
        }
        current += rangeWeight;
    }
    
    // Fallback
    return dist.values.empty() ? dist.ranges[0].first : dist.values[0];
}

void SVModel::setupDistributionBranching() {
    if (distributionConstraints.empty()) {
        return;
    }
    
    std::vector<Gecode::IntVar> distVars;
    std::vector<DistributionData> distData;
    std::vector<std::string> distVarNames;
    
    for (const auto& [varName, data] : distributionConstraints) {
        if (intVars.count(varName)) {
            distVars.push_back(intVars[varName]);
            distData.push_back(data);
            distVarNames.push_back(varName);
        } else if (varName.find('[') != std::string::npos) {
            auto [arrayName, index] = parseArrayElementName(varName);
            if (intArrayVars.count(arrayName) && index >= 0 && index < intArrayVars[arrayName].size()) {
                // Create a temporary IntVar that references the array element
                Gecode::IntVar elementVar = intArrayVars[arrayName][index];
                distVars.push_back(elementVar);
                distData.push_back(data);
                distVarNames.push_back(varName);
            }
        }
    }
    
    if (!distVars.empty()) {
        new (*this) DistBrancher(*this, distVars, distData, distVarNames, rnd);
        
        if (debugMode) {
            std::cout << "Set up distribution branching for " << distVars.size() << " variables" << std::endl;
        }
    }
}