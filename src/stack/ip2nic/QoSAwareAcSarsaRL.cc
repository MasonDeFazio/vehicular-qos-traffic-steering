/*
 * QoSAwareQoSAwareAcSarsaRL.cc
 *
 *  Created on: Jan 21, 2026
 *      Author: mason
 */

#include "stack/ip2nic/QoSAwareAcSarsaRL.h"
#include "common/LteControlInfo.h"
#include "stack/ip2nic/QoSManager.h"


#include <assert.h>
#include <iostream>
#include <vector>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <tuple>
#include <string>

using namespace std;

// Constants
const int STATE_5G = 0;
const int STATE_4G = 1;
const int ACTION_STAY = 0;
const int ACTION_SWITCH = 1;
const double ALPHA_CRITIC = 0.05; // Reduced Learning rate for Critic
const double ALPHA_ACTOR = 0.05;  // Reduced Learning rate for Actor
const double GAMMA = 0.9;         // Discount factor
const double ac_EPSILON = 0.1;       // Increased Exploration rate
const int MAX_ITERATIONS = 10;   // Maximum iterations per episode

double count_acsara = 0;
bool isPerformedAnalysis_QoSAwareAcSarsaRL = false;
double finishSimTime_QoSAwareAcSarsaRL = 0;

// RAT * QOS CLASS = 16 States
const int NUM_STATES = 16;
const int NUM_QOS_CLASSES = 8;

#include <unordered_map>
//static std::unordered_map<MacNodeId, int> lastRatState;


using namespace inet;

QoSAwareAcSarsaRL::QoSAwareAcSarsaRL()
{
    //constructor





    //initialize value and policy

    V = std::vector<double>(NUM_STATES, 0.0);

    policy = std::vector<std::vector<double>>(
        NUM_STATES,
        std::vector<double>(2, 0.5)
    );



}
QoSAwareAcSarsaRL::~QoSAwareAcSarsaRL()
{
    //destructor

}

static inline int makeState(int ratState, int tosClass) {
    // ratState: 0=5G, 1=4G
    // tosClass: 0..7
    return ratState * NUM_QOS_CLASSES + tosClass; // 0..15
}

static inline int getRatFromState(int s) {
    return s / NUM_QOS_CLASSES; // 0 or 1
}

static inline int getTosFromState(int s) {
    return s % NUM_QOS_CLASSES; // 0..7
}


void QoSAwareAcSarsaRL::loadNodeRssiData(const string& filePath) {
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

void QoSAwareAcSarsaRL::loadNodeDistanceData(const string& filePath) {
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

void QoSAwareAcSarsaRL::loadNodeTowerLoadData(const std::string& filePath) {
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

void QoSAwareAcSarsaRL::loadPDRValues(const std::string& filename) {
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

void QoSAwareAcSarsaRL::printCombinedDataMap() {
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
double QoSAwareAcSarsaRL::generateRSSI(MacNodeId combined_nodeId, int index) {
    auto it = combinedDataMap.find({combined_nodeId, index});
    if (it != combinedDataMap.end()) {
//        std::cout << "outside combined_nodeId " << combined_nodeId << endl;
//        std::cout << "outside rssi " << std::get<0>(it->second) << endl;
        return std::get<0>(it->second); // Return Avg RSSI value
    }
    return 0; // Default value in case of missing data
}

// Function to retrieve Distance from the combined map
double QoSAwareAcSarsaRL::generateDistance(MacNodeId combined_nodeId, int index) {
    auto it = combinedDataMap.find({combined_nodeId, index});
    if (it != combinedDataMap.end()) {
//        std::cout << "outside combined_nodeId " << combined_nodeId << endl;
//        std::cout << "outside distance " << std::get<1>(it->second) << endl;
        return std::get<1>(it->second); // Return Distance value
    }
    return 1000; // Default value in case of missing data
}

// Function to retrieve Tower Load from the combined map
double QoSAwareAcSarsaRL::generateTowerLoad(MacNodeId combined_nodeId, int index) {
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

double QoSAwareAcSarsaRL::generatePDR(MacNodeId combined_nodeId, int index) {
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
//double QoSAwareAcSarsaRL::generateRSSI(MacNodeId combined_nodeId, int index) {
//    return 10.0 + static_cast<double>(rand()) / RAND_MAX * 90.0; // Random PDR from 10 to 100
//}
//
//// Function to generate random between 10 and 100
//double QoSAwareAcSarsaRL::generateDistance(MacNodeId combined_nodeId, int index) {
//    return 10.0 + static_cast<double>(rand()) / RAND_MAX * 90.0; // Random PDR from 10 to 100
//}
//
//// Function to generate random between 10 and 100
//double QoSAwareAcSarsaRL::generateTowerLoad(MacNodeId combined_nodeId, int index) {
//    return 10.0 + static_cast<double>(rand()) / RAND_MAX * 90.0; // Random PDR from 10 to 100
//}
//
//// Function to generate random between 10 and 100
//double QoSAwareAcSarsaRL::generatePDR(MacNodeId combined_nodeId, int index) {
//    return 10.0 + static_cast<double>(rand()) / RAND_MAX * 90.0; // Random PDR from 10 to 100
//}

void QoSAwareAcSarsaRL::setLastAction(int ueId, int action)
{
    lastAction[ueId] = action;
}

int QoSAwareAcSarsaRL::getLastAction(int ueId) const
{
    auto it = lastAction.find(ueId);
    return (it != lastAction.end()) ? it->second : ACTION_STAY;
}


double QoSAwareAcSarsaRL::normalizePDR(double pdr) {
    return (pdr / 100.0) * 10.0; // Scale pdr from [0, 100] to [0, 10]
}

double QoSAwareAcSarsaRL::calculateValueFunction(
    double /*rssi*/, double /*distance*/, double /*towerLoad*/
) {
    return 0.0;
}

static inline double softmax(double a, double b, int which) {
    double maxv = std::max(a, b);
    double ea = std::exp(a - maxv);
    double eb = std::exp(b - maxv);
    return (which == 0) ? ea / (ea + eb) : eb / (ea + eb);
}


// Uses Epsilon Greedy (UPDATE)
int QoSAwareAcSarsaRL::chooseAction(
    int state,
    const vector<vector<double>>& pref
) {
    std::uniform_real_distribution<double> uniform01(
        0.0,
        1.0
    );

    if (uniform01(rng) < ac_EPSILON) {
        return
            (uniform01(rng) < 0.5)
                ? ACTION_STAY
                : ACTION_SWITCH;
    }

    double pStay =
        softmax(
            pref[state][0],
            pref[state][1],
            0
        );

    return
        (uniform01(rng) < pStay)
            ? ACTION_STAY
            : ACTION_SWITCH;
}



//UPDATED FOR QoS AWARE
int QoSAwareAcSarsaRL::getNextState(int state, int action) {
    int rat = getRatFromState(state);
    int tos = getTosFromState(state);

    if (action == ACTION_STAY) {
        return state; // keep rat and tos
    }

    // switch RAT only
    int nextRat = (rat == STATE_5G) ? STATE_4G : STATE_5G;
    return makeState(nextRat, tos);
}

static inline double clamp01(double x) {
    return std::max(0.0, std::min(1.0, x));
}




//Mason's Previous Reward Function
double rewardQoSBasic(
        double latencySec,   // seconds
        double pdr,          // [0,1]
        double towerLoad,    // [0,1]
        int tos,
        bool didSwitch
) {
    double r = 0.0;

    // -------------------------
    // QoS targets (EXACT)
    // -------------------------
    double latencyTarget = 0.6;
    double pdrTarget     = 0.9;
    double loadTarget    = 0.8;

    switch (tos) {
        case 1: latencyTarget = 0.010; pdrTarget = 0.99; loadTarget = 0.95; break; // Ultra Safe
        case 2: latencyTarget = 0.100; pdrTarget = 0.99; loadTarget = 0.90; break; // Road Hazard
        case 3: latencyTarget = 0.500; pdrTarget = 0.99; loadTarget = 0.80; break; // Traffic Info
        case 4: latencyTarget = 0.600; pdrTarget = 0.97; loadTarget = 0.80; break; // Voice
        case 5: latencyTarget = 0.600; pdrTarget = 0.99; loadTarget = 0.75; break; // Video
        case 6: latencyTarget = 0.600; pdrTarget = 0.95; loadTarget = 0.60; break; // Bulk
        case 7: latencyTarget = 0.600; pdrTarget = 0.90; loadTarget = 0.50; break; // Scavenger
        default:
            return 0.0;  // tos 0 dummy
    }

    // -------------------------
    // Latency (binary constraint)
    // -------------------------
    if (latencySec <= latencyTarget)
        r += 1.0;
    else
        r -= 2.0 * (latencySec / latencyTarget);

    // -------------------------
    // PDR (binary constraint)
    // -------------------------
    if (pdr >= pdrTarget)
        r += 1.0;
    else
        r -= 2.0 * (pdrTarget - pdr);

    // -------------------------
    // Tower load (soft constraint)
    // -------------------------
    if (towerLoad > loadTarget)
        r -= (towerLoad - loadTarget);

    // -------------------------
    // Switching penalty
    // -------------------------
    if (didSwitch)
        r -= 0.05;

    // Clamp reward for stability
    r = std::max(-4.0, std::min(4.0, r));
    return r;
}



//Mason's Previous Reward Function
double QoSAwareAcSarsaRL::rewardFunction(
        double latencySec,   // seconds
        double pdr,          // [0,1]
        double towerLoad,    // [0,1]
        int tos,
        bool didSwitch
) {
    double r = 0.0;

    // -------------------------
    // QoS targets (EXACT)
    // -------------------------
    double latencyTarget = 0.6;
    double pdrTarget     = 0.9;
    double loadTarget    = 0.8;


    // pull target values
    auto target = qosManager->getTargetForTos(tos);

    latencyTarget = target.latency;
    pdrTarget = target.pdr;
    loadTarget = target.load;



    //Violations
    bool latencyViolation = latencySec > latencyTarget;
    bool pdrViolation = pdr < pdrTarget;
    bool loadViolation = towerLoad > loadTarget;

    int totalViolations = 0;
    if (latencyViolation) totalViolations++;
    if (pdrViolation) totalViolations++;
    if (loadViolation) totalViolations++;


    double latencyReward = 0.0;
    double pdrReward = 0.0;
    double loadReward = 0.0;
    double switchReward = 0.0;

    // Latency
    if (latencySec <= latencyTarget)
        latencyReward = 1.0;
    else
        latencyReward = -2.0 * ((latencySec - latencyTarget) / latencyTarget);

    // PDR
    if (pdr >= pdrTarget)
        pdrReward = 1.0;
    else
        pdrReward = -5.0 * (pdrTarget - pdr);

    // Load
    if (towerLoad <= loadTarget)
        loadReward = 0.3 * (loadTarget - towerLoad);
    else
        loadReward = -(towerLoad - loadTarget);

    // Switch
    if (didSwitch)
        switchReward = -0.05;

    // Total reward
    r = latencyReward + pdrReward + loadReward + switchReward;

    double unclampedReward = r;



    // Clamp reward for stability
    r = std::max(-4.0, std::min(4.0, r));





/*    violationFile
        << simTime().dbl() << ","
        << tos << ","
        << latencySec << ","
        << latencyTarget << ","
        << pdr << ","
        << pdrTarget << ","
        << towerLoad << ","
        << loadTarget << ","
        << latencyViolation << ","
        << pdrViolation << ","
        << loadViolation << ","
        << totalViolations << ","
        << didSwitch << ","
        << r << "\n";*/



    return r;
}










QoSAwareAcSarsaRL::RLDecision QoSAwareAcSarsaRL::actorCriticSARSA(MacNodeId ueId, int tos)
{

    //Return Type
    RLDecision decision;

    // ---------- persistent learning memory ----------
    //static bool initialized = false;
/*
    static std::vector<double> V(NUM_STATES, 0.0);
    static std::vector<std::vector<double>> policy(
        NUM_STATES, std::vector<double>(2, 0.5)); // [STAY, SWITCH]
*/

/*    static std::unordered_map<MacNodeId, int> prevState;
    static std::unordered_map<MacNodeId, int> prevAction;
    static std::unordered_map<MacNodeId, bool> hasPrev;*/

    if (!rngInitialized) {
        const char* repetitionText =
            getEnvir()
                ->getConfigEx()
                ->getVariable("repetition");

        const int repetition =
            repetitionText != nullptr
                ? std::stoi(repetitionText)
                : 0;

        const unsigned int rlSeed =
            12345u
            + static_cast<unsigned int>(ueId)
            + 100000u * static_cast<unsigned int>(repetition);

        rng.seed(rlSeed);
        rngInitialized = true;

        EV_INFO << "[RL RNG] UE=" << ueId
                << " repetition=" << repetition
                << " seed=" << rlSeed
                << endl;
    }

    std::uniform_real_distribution<double> uniform01(
        0.0,
        1.0
    );


    // ---------- current state ----------
    int rat = lastRatState.count(ueId) ? lastRatState[ueId] : STATE_5G;
    int s = makeState(rat, tos);

    // ---------- choose action ----------
    int a;

    if (!learningEnabled)
    {
        // Frozen model: use the learned policy without epsilon exploration.
        // This version is deterministic.
        a =
            (policy[s][ACTION_STAY] >=
             policy[s][ACTION_SWITCH])
                ? ACTION_STAY
                : ACTION_SWITCH;
    }
    else if (uniform01(rng) < ac_EPSILON)
    {
        a =
            (uniform01(rng) < 0.5)
                ? ACTION_STAY
                : ACTION_SWITCH;
    }
    else
    {
        a =
            (policy[s][ACTION_STAY] >
             uniform01(rng))
                ? ACTION_STAY
                : ACTION_SWITCH;
    }

    setLastAction(ueId, a);

    // ---------- SARSA update (ONLY if we have previous state) ----------
    if (hasPrev) {

        int s_prev = prevState;
        int a_prev = prevAction;

        int prevRat = getRatFromState(s_prev);

        int usedRat = (a_prev == 1) ? (1 - prevRat) : prevRat;





        // ----- distance (soft penalty) -----
        //double dist = generateDistance(ueId, 0);   // REMOVE DISTANCE
        //double distance = generateDistance(ueId, 0);
        //double towerLoad = generateTowerLoad(ueId, 0);
        //double pdr = generatePDR(ueId, 0);

        //double latency = (prevRat == STATE_5G) ? 0.005 : 0.220;
        //double towerLoad = (prevRat == STATE_5G) ? 0.95 : 0.20;
        //double pdr = (prevRat == STATE_5G) ? 0.995 : 0.975;
        double distance = 0.0;



        double latency = qosManager->getLatency(ueId, usedRat);
        double pdr = qosManager->getPdr(ueId);
        double towerLoad = qosManager->getRatLoad(usedRat);




        bool syntheticTest = true;

        if (syntheticTest)
        {
            bool groupA = (ueId % 2 == 0);

            if (groupA)
            {
                // Vehicles with good 5G conditions
                latency   = (usedRat == 0) ? 0.050 : 0.180;
                pdr       = (usedRat == 0) ? 0.95  : 0.85;
                towerLoad = (usedRat == 0) ? 0.40  : 0.65;
            }
            else
            {
                // Vehicles with poor 5G conditions
                latency   = (usedRat == 0) ? 0.250 : 0.080;
                pdr       = (usedRat == 0) ? 0.55  : 0.95;
                towerLoad = (usedRat == 0) ? 0.90  : 0.35;
            }
        }




        bool didSwitch = (a_prev == ACTION_SWITCH);

        //std::cout << ueId << "  " << towerLoad << endl;
        // ----- reward (VERY SIMPLE & STABLE) -----

        int tos_prev = getTosFromState(s_prev);
        double reward = rewardFunction(
                latency,   // seconds
                pdr,          // [0,1]
                towerLoad,    // [0,1]
                tos_prev,
                didSwitch
        );
        decision.reward = reward;


        ueSampleCount[ueId]++;


        // DEBUG PRINT HERE
/*
        if(ueId == 12061){
            std::cout << "[REWARD] UE=" << ueId
                      << " ToS=" << tos_prev
                      << " PrevRAT=" << prevRat
                      << " PrevAction =" << a_prev
                      << " UsedRat =" << usedRat
                      << " Lat=" << latency
                      << " PDR=" << pdr
                      << " Load=" << towerLoad
                      << " Reward=" << reward
                      << std::endl;
        }
*/




        //Pot reward
        packetCounter++;







        // ----- next state -----
        int nextRat =
            (a_prev == ACTION_SWITCH)
                ? ((prevRat == STATE_5G) ? STATE_4G : STATE_5G)
                : prevRat;


        int s_next = makeState(nextRat, tos_prev);







        // ----- choose next action (SARSA) -----
        int a_next =
            (policy[s_next][ACTION_STAY] >
             uniform01(rng))
                ? ACTION_STAY
                : ACTION_SWITCH;

        // ======================================================
        // LEARNING UPDATE
        // Skip this entire section when the model is frozen.
        // ======================================================
        if (learningEnabled) {

            stateSampleCount[s_prev]++;
            flStateSamples[s_prev]++;

            // ----- TD error -----
            double td =
                reward + GAMMA * V[s_next] - V[s_prev];

            // ----- critic update -----
            V[s_prev] += ALPHA_CRITIC * td;

            // ----- actor update -----
            double &pStay = policy[s_prev][ACTION_STAY];

            double grad =
                (a_prev == ACTION_STAY)
                    ? (1.0 - pStay)
                    : (-pStay);

            pStay += ALPHA_ACTOR * td * grad;

            // Clamp for stability
            pStay = std::min(0.95, std::max(0.05, pStay));

            policy[s_prev][ACTION_SWITCH] = 1.0 - pStay;
        }
    }

    // ---------- store for next packet ----------
    prevState = s;
    prevAction = a;
    hasPrev = true;

    // ---------- apply action ----------
    if (a == ACTION_SWITCH)
        rat = (rat == STATE_5G) ? STATE_4G : STATE_5G;

    lastRatState[ueId] = rat;






    decision.networkType = rat;
    return decision;
}



QoSAwareAcSarsaRL::LocalModelUpdate QoSAwareAcSarsaRL::getLocalModel(MacNodeId ueId)
{
    LocalModelUpdate update;

    update.ueId = ueId;
    update.numSamples = ueSampleCount[ueId];
    update.V = V;
    update.policy = policy;
    update.stateSamples = flStateSamples;

    return update;
}


void QoSAwareAcSarsaRL::printLocalModel(MacNodeId ueId)
{
    LocalModelUpdate m = getLocalModel(ueId);

    std::cout << "[LOCAL MODEL] UE=" << m.ueId
              << " Samples=" << m.numSamples
              << std::endl;

    for (int s = 0; s < NUM_STATES; s++) {
        std::cout << "State " << s
                  << " V=" << m.V[s]
                  << " P_STAY=" << m.policy[s][ACTION_STAY]
                  << " P_SWITCH=" << m.policy[s][ACTION_SWITCH]
                  << std::endl;
    }
}

void QoSAwareAcSarsaRL::setFederatedServer(cModule* server)
{
    flServer = server;
}
void QoSAwareAcSarsaRL::setLearningEnabled(bool enabled)
{
    learningEnabled = enabled;
}

bool QoSAwareAcSarsaRL::isLearningEnabled() const
{
    return learningEnabled;
}

void QoSAwareAcSarsaRL::setGlobalModel(
    const std::vector<double>& newV,
    const std::vector<std::vector<double>>& newPolicy
)
{
    V = newV;
    policy = newPolicy;


}

void QoSAwareAcSarsaRL::resetFlStateSamples()
{
    std::fill(
        flStateSamples.begin(),
        flStateSamples.end(),
        0
    );
}






