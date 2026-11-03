/*
 * QoSAwareAcSarsaRL.h
 *
 *  Created on: Jan 21, 2026
 *      Author: mason
 */



#include <unordered_map>


#include <omnetpp.h>
#include <inet/networklayer/common/NetworkInterface.h>
#include "common/LteControlInfo.h"
#include "common/LteCommon.h"
#include "common/LteControlInfo.h"
#include <assert.h>
#include <iostream>
#include <vector>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <tuple>
#include <fstream>
#include <random>

using namespace omnetpp;

using namespace std;



#ifndef STACK_IP2NIC_QOSAWAREACSARSARL_H_
#define STACK_IP2NIC_QOSAWAREACSARSARL_H_

class QoSManager;

class QoSAwareAcSarsaRL {



protected:
    QoSManager *qosManager = nullptr;
    std::unordered_map<MacNodeId, int> lastAction;
    std::unordered_map<MacNodeId, int> lastRatState;

    //FL Server
    cModule* flServer = nullptr;
    int flSendCounter = 0;

    bool learningEnabled = true;

    static constexpr int NUM_STATES = 16;


    // Independent random generator for this UE's RL model
    std::mt19937 rng;
    bool rngInitialized = false;


    long packetCounter = 0;


    //Value and Policy
    std::vector<double> V;
    std::vector<std::vector<double>> policy;

    int prevState = -1;
    int prevAction = -1;
    bool hasPrev = false;

    std::unordered_map<MacNodeId, int> ueSampleCount;

    std::vector<long> stateSampleCount =
        std::vector<long>(NUM_STATES, 0);

    std::vector<long> flStateSamples =
        std::vector<long>(NUM_STATES, 0);


    std::string basePath =
        "/home/mason/Research/Project_MultiRAT_TS_USRA/simu5G/simulations/NR/MultiRATHO_v5/results/";
public:

    struct LocalModelUpdate {
        MacNodeId ueId;
        int numSamples;
        std::vector<double> V;
        std::vector<std::vector<double>> policy;
        std::vector<long> stateSamples;
    };

    struct RLDecision {
        int networkType = 0;
        double reward = 0.0;
    };

    void resetFlStateSamples();


    QoSAwareAcSarsaRL();
    virtual ~QoSAwareAcSarsaRL();

    void setQoSManager(QoSManager *q) { qosManager = q; }

    int getLastAction(int ueId) const;
    void setLastAction(int ueId, int action);

    double rewardFunction(double latencySec, double pdr, double towerLoad, int tos, bool didSwitch);

    double generateRSSI(MacNodeId combined_nodeId, int index);
    double generateDistance(MacNodeId combined_nodeId, int index);
    double generateTowerLoad(MacNodeId combined_nodeId, int index);
    double generatePDR(MacNodeId combined_nodeId, int index);
    double normalizePDR(double pdr);
    double calculateValueFunction(double rssi, double minDistance, double towerLoad);
    int chooseAction(int state, const vector<vector<double>> &policy);
    int getNextState(int state, int action);
    RLDecision actorCriticSARSA(MacNodeId combined_nodeId, int tos);
    void loadNodeRssiData(const string& filePath);
    void loadNodeDistanceData(const string& filePath);
    void loadNodeTowerLoadData(const std::string& filePath);
    void printCombinedDataMap();
    void loadPDRValues(const std::string& filename);
    map<MacNodeId, vector<pair<MacNodeId, double>>> nodeRssiMap;
    map<MacNodeId, vector<pair<MacNodeId, double>>> nodeDistanceMap;
    map<MacNodeId, double> nodeTowerLoadMap;
    std::map<std::pair<MacNodeId, MacNodeId>, std::tuple<double, double, double>> combinedDataMap;
    std::vector<double> pdr_values;

    std::string QoSAwareAcSarsaRL_filePath = "/home/mason/Research/Project_MultiRAT_TS_Original/simu5G/src/DataFiles/";

    void setLearningEnabled(bool enabled);
    bool isLearningEnabled() const;

    LocalModelUpdate getLocalModel(MacNodeId ueId);
    void printLocalModel(MacNodeId ueId);
    void setFederatedServer(cModule* server);
    void setGlobalModel(
        const std::vector<double>& newV,
        const std::vector<std::vector<double>>& newPolicy
    );
};

#endif /* STACK_IP2NIC_ACSARSARL_H_ */

