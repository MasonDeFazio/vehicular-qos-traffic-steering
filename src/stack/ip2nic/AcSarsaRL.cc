#include "stack/ip2nic/AcSarsaRL.h"
#include "common/LteControlInfo.h"

#include <assert.h>
#include <iostream>
#include <vector>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <tuple>

using namespace std;

// Constants
const int STATE_5G = 0;
const int STATE_4G = 1;
const int ACTION_STAY = 0;
const int ACTION_SWITCH = 1;
const double ALPHA_CRITIC = 0.05; // Reduced Learning rate for Critic
const double ALPHA_ACTOR = 0.05;  // Reduced Learning rate for Actor
const double GAMMA = 0.9;         // Discount factor
const double ac_EPSILON = 0.2;       // Increased Exploration rate
const int MAX_ITERATIONS = 10;   // Maximum iterations per episode

double AcSarsaRL::count_acsara = 0;
bool isPerformedAnalysis_AcSarsaRL = false;
double finishSimTime_AcSarsaRL = 0;

using namespace inet;

AcSarsaRL::AcSarsaRL()
{
    //constructor
}
AcSarsaRL::~AcSarsaRL()
{
    //destructor
}

void AcSarsaRL::loadNodeRssiData(const string& filePath) {
    ifstream file(filePath);
    if (!file.is_open()) {
        cerr << "Failed to open the file: " << filePath << endl;
        return;
    }

    string line;
    nodeRssiMap.clear(); // Clear previous data
    combinedDataMap.clear(); // Clear previous combined data

    while (getline(file, line)) {
        stringstream ss(line);
        string label;
        MacNodeId nodeId;
        MacNodeId towerId;
        double avgRssi;

        // Parse NodeId
        ss >> label >> nodeId;
        if (label != "NodeId:") {
            cerr << "Error parsing NodeId from line: " << line << endl;
            continue;
        }

        // Parse TowerId
        ss >> label >> towerId;
        if (label != "TowerId:") {
            cerr << "Error parsing TowerId from line: " << line << endl;
            continue;
        }

        // Parse Avg RSSI
        ss >> label >> avgRssi;
        if (label != "AvgRSSI:") {
            cerr << "Error parsing Avg RSSI label from line: " << line << endl;
            continue;
        }

        // Store in the map
        nodeRssiMap[nodeId].emplace_back(towerId, avgRssi);

        // Store in the combined map
        auto& dataTuple = combinedDataMap[{nodeId, towerId}];
        std::get<0>(dataTuple) = avgRssi;
    }
    file.close();
}

void AcSarsaRL::loadNodeDistanceData(const string& filePath) {
    ifstream file(filePath);
    if (!file.is_open()) {
        cerr << "Failed to open the file: " << filePath << endl;
        return;
    }

    string line;
    while (getline(file, line)) {
        stringstream ss(line);
        string label;
        MacNodeId nodeId;
        MacNodeId towerId;
        double distance;

        // Parse NodeId
        ss >> label >> nodeId;
        if (label != "NodeId:") {
            cerr << "Error parsing NodeId from line: " << line << endl;
            continue;
        }

        // Parse TowerId
        ss >> label >> towerId;
        if (label != "TowerId:") {
            cerr << "Error parsing TowerId from line: " << line << endl;
            continue;
        }

        // Parse Distance
        ss >> label >> distance;
        if (label != "Distance:") {
            cerr << "Error parsing Distance label from line: " << line << endl;
            continue;
        }

        // Store in the map
        nodeRssiMap[nodeId].emplace_back(towerId, distance);

        auto& dataTuple = combinedDataMap[{nodeId, towerId}];
        std::get<1>(dataTuple) = distance;
    }
    file.close();
}

void AcSarsaRL::loadNodeTowerLoadData(const std::string& filePath) {
    std::ifstream file(filePath);
    if (!file.is_open()) {
        std::cerr << "Failed to open the file: " << filePath << std::endl;
        return;
    }

    std::string line;
    while (getline(file, line)) {
        std::stringstream ss(line);
        std::string label;
        MacNodeId towerId;
        double towerload;

        // Parse TowerId
        ss >> label >> towerId;
        if (label != "TowerId:") {
            std::cerr << "Error parsing TowerId from line: " << line << std::endl;
            continue;
        }

        // Parse Avg Load
        ss >> label >> towerload;
        if (label != "AvgLoad:") {
            std::cerr << "Error parsing Avg Load label from line: " << line << std::endl;
            continue;
        }

        // Store or overwrite the load value for this towerId
        nodeTowerLoadMap[towerId] = towerload;

        // Update all entries in the combined map that correspond to this TowerId
        for (auto& [key, dataTuple] : combinedDataMap) {
            if (key.second == towerId) {
                std::get<2>(dataTuple) = towerload;
            }
        }
    }
    file.close();
}

void AcSarsaRL::loadPDRValues(const std::string& filename) {
    std::ifstream file(filename);
    std::string line;
    double value;

    if (!file.is_open()) {
        std::cerr << "Unable to open file: " << filename << std::endl;
        return;
    }

    pdr_values.clear();  // Clear previous data
    while (std::getline(file, line)) {
        std::istringstream iss(line);
        if (iss >> value) {
            pdr_values.push_back(value);
        }
    }
    file.close();
}

void AcSarsaRL::printCombinedDataMap() {
    for (const auto& entry : combinedDataMap) {
        MacNodeId nodeId = entry.first.first;
        MacNodeId towerId = entry.first.second;
        const auto& dataTuple = entry.second;
        double avgRssi = std::get<0>(dataTuple);
        double distance = std::get<1>(dataTuple);
        double towerLoad = std::get<2>(dataTuple);

        std::cout << "printCombinedDataMap - "
                  << "NodeId: " << nodeId
                  << ", TowerId: " << towerId
                  << ", AvgRSSI: " << avgRssi
                  << ", Distance: " << distance
                  << ", TowerLoad: " << towerLoad
                  << std::endl;
    }
}

// Function to retrieve RSSI from the combined map
double AcSarsaRL::generateRSSI(MacNodeId combined_nodeId, int index) {
    auto it = combinedDataMap.find({combined_nodeId, index});
    if (it != combinedDataMap.end()) {
//        std::cout << "outside combined_nodeId " << combined_nodeId << endl;
//        std::cout << "outside rssi " << std::get<0>(it->second) << endl;
        return std::get<0>(it->second); // Return Avg RSSI value
    }
    return 0; // Default value in case of missing data
}

// Function to retrieve Distance from the combined map
double AcSarsaRL::generateDistance(MacNodeId combined_nodeId, int index) {
    auto it = combinedDataMap.find({combined_nodeId, index});
    if (it != combinedDataMap.end()) {
//        std::cout << "outside combined_nodeId " << combined_nodeId << endl;
//        std::cout << "outside distance " << std::get<1>(it->second) << endl;
        return std::get<1>(it->second); // Return Distance value
    }
    return 1000; // Default value in case of missing data
}

// Function to retrieve Tower Load from the combined map
double AcSarsaRL::generateTowerLoad(MacNodeId combined_nodeId, int index) {
    for (const auto& [key, dataTuple] : combinedDataMap) {
        // Check if both combined_nodeId and index match
        if (key.first == combined_nodeId && key.second == index) {
//            std::cout << "Tower Load found: " << std::get<2>(dataTuple) << std::endl;
            return std::get<2>(dataTuple); // Return Tower Load value
        }
    }
//    std::cout << "Default Tower Load used for combined_nodeId: " << combined_nodeId << " with index: " << index << std::endl;
    return 0.7; // Default value in case of missing data
}

double AcSarsaRL::generatePDR(MacNodeId combined_nodeId, int index) {
    // Ensure index is within the bounds of the loaded PDR values
    if (index >= 0 && index < pdr_values.size()) {
//        std::cout << "outside combined_nodeId " << combined_nodeId << endl;
//        std::cout << "outside pdr " << pdr_values[index] << endl;
        return pdr_values[index];
    } else {
        // Handle out-of-bounds index (e.g., return a default value or error)
//        std::cerr << "Index out of bounds" << std::endl;
        return 0.0;
    }
}

//// Function to generate random between 10 and 100
//double AcSarsaRL::generateRSSI(MacNodeId combined_nodeId, int index) {
//    return 10.0 + static_cast<double>(rand()) / RAND_MAX * 90.0; // Random PDR from 10 to 100
//}
//
//// Function to generate random between 10 and 100
//double AcSarsaRL::generateDistance(MacNodeId combined_nodeId, int index) {
//    return 10.0 + static_cast<double>(rand()) / RAND_MAX * 90.0; // Random PDR from 10 to 100
//}
//
//// Function to generate random between 10 and 100
//double AcSarsaRL::generateTowerLoad(MacNodeId combined_nodeId, int index) {
//    return 10.0 + static_cast<double>(rand()) / RAND_MAX * 90.0; // Random PDR from 10 to 100
//}
//
//// Function to generate random between 10 and 100
//double AcSarsaRL::generatePDR(MacNodeId combined_nodeId, int index) {
//    return 10.0 + static_cast<double>(rand()) / RAND_MAX * 90.0; // Random PDR from 10 to 100
//}

double AcSarsaRL::normalizePDR(double pdr) {
    return (pdr / 100.0) * 10.0; // Scale pdr from [0, 100] to [0, 10]
}

// Calculate value function using a normalized combination of RSSI, Min Distance, Tower Load
double AcSarsaRL::calculateValueFunction(double rssi, double distance, double towerLoad) {
    // Normalize each component to a 0-1 range
    double normalizedRSSI = (rssi + 100) / 20.0; // Normalize RSSI to the range 0-10 with min = -100 and max = 100
    double normalizedDistance = distance / 200.0;    // Normalize distance to the range 0-10 with min = 0 and max = 2000
    double normalizedLoad = towerLoad * 10.0;    // Normalize tower load to the range 0-10 with min = 0 and max = 1

    return normalizedRSSI;
    return normalizedDistance;
    return normalizedLoad;

    // Equal weights for each component
//    double weight = 1.0 / 3.0; // Equal weight for all three components
    double weightRSSI = 0.5;      // 50% weight for RSSI
    double weightDistance = 0.3;  // 30% weight for Distance
    double weightLoad = 0.2;      // 20% weight for Load

    // Calculate and return the weighted sum of the normalized components
//    return weight * (normalizedRSSI + normalizedDistance + normalizedLoad);
    double weight = ((weightRSSI * normalizedRSSI) +
                        (weightDistance * normalizedDistance) +
                        (weightLoad * normalizedLoad));
    return weight;
}

// Utility functions
int AcSarsaRL::chooseAction(int state, const vector<vector<double>> &policy) {
    double prob = static_cast<double>(rand()) / RAND_MAX;
    return (prob < policy[state][ACTION_STAY]) ? ACTION_STAY : ACTION_SWITCH;
}

int AcSarsaRL::getNextState(int state, int action) {
    if (action == ACTION_STAY) {
        return state; // Stay in the same state
    } else {
        return (state == STATE_5G) ? STATE_4G : STATE_5G; // Switch states
    }
}

AcSarsaRL::RLDecision
AcSarsaRL::actorCriticSARSA(MacNodeId combined_nodeId)
{
    vector<double> valueFunction(2, 0.0);
    vector<vector<double>> policy(
        2,
        vector<double>(2, 0.5)
    );

    srand(static_cast<unsigned int>(time(0)));

    int episodes = 10;

    double totalReward = 0.0;
    long long rewardCount = 0;

    for (int ep = 0; ep < episodes; ++ep)
    {
        int state = rand() % 2;
        int action = chooseAction(state, policy);

        int index = 0;

        double rssi =
            generateRSSI(combined_nodeId, index);

        double distance =
            generateDistance(combined_nodeId, index);

        double towerLoad =
            generateTowerLoad(combined_nodeId, index);

        int iterations = 0;

        while (iterations++ < MAX_ITERATIONS)
        {
            index++;

            int nextState =
                getNextState(state, action);

            double pdr =
                generatePDR(combined_nodeId, index);

            if (state == STATE_5G)
            {
                pdr = 0.995;
                towerLoad = 0.85;
            }
            else
            {
                pdr = 0.985;
                towerLoad = 0.30;
            }

            double reward = normalizePDR(pdr);

            totalReward += reward;
            rewardCount++;

            valueFunction[state] =
                calculateValueFunction(
                    rssi,
                    distance,
                    towerLoad
                );

            int nextAction =
                chooseAction(nextState, policy);

            double tdError =
                reward
                + GAMMA * valueFunction[nextState]
                - valueFunction[state];

            valueFunction[state] +=
                ALPHA_CRITIC * tdError;

            policy[state][action] +=
                ALPHA_ACTOR
                * tdError
                * (1 - policy[state][action]);

            policy[state][1 - action] =
                1 - policy[state][action];

            state = nextState;
            action = nextAction;

            rssi =
                generateRSSI(combined_nodeId, index);

            distance =
                generateDistance(combined_nodeId, index);

            towerLoad =
                generateTowerLoad(
                    combined_nodeId,
                    index
                );

            if (abs(tdError) < 0.001)
                break;
        }
    }

    double max5g = std::max(
        policy[STATE_5G][ACTION_STAY],
        policy[STATE_5G][ACTION_SWITCH]
    );

    double max4g = std::max(
        policy[STATE_4G][ACTION_STAY],
        policy[STATE_4G][ACTION_SWITCH]
    );

    RLDecision result;

    if (max5g > max4g)
        result.networkType = 0;
    else if (max4g > max5g)
        result.networkType = 1;
    else
        result.networkType = -1;

    result.reward =
        rewardCount > 0
            ? totalReward /
                static_cast<double>(rewardCount)
            : 0.0;

    return result;
}

AcSarsaRL::RLDecision
AcSarsaRL::callAcSarsaRL(
    MacNodeId combined_nodeId
)
{
    loadNodeRssiData(
        AcSarsaRL_filePath
        + "avgNodeTowerRssi.txt"
    );

    loadNodeDistanceData(
        AcSarsaRL_filePath
        + "distance.txt"
    );

    loadNodeTowerLoadData(
        AcSarsaRL_filePath
        + "toweLoadData.txt"
    );

    loadPDRValues(
        AcSarsaRL_filePath
        + "pdr.txt"
    );

    return actorCriticSARSA(combined_nodeId);
}
