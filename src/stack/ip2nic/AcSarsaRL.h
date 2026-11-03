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

using namespace std;

#ifndef STACK_IP2NIC_ACSARSARL_H_
#define STACK_IP2NIC_ACSARSARL_H_

class QoSManager;

class AcSarsaRL {
protected:
    QoSManager *qosManager = nullptr;
public:
    AcSarsaRL();
    virtual ~AcSarsaRL();

    struct RLDecision
    {
        int networkType = -1;
        double reward = 0.0;
    };

    static double count_acsara;

    void setQoSManager(QoSManager *q) { qosManager = q; }

    double generateRSSI(MacNodeId combined_nodeId, int index);
    double generateDistance(MacNodeId combined_nodeId, int index);
    double generateTowerLoad(MacNodeId combined_nodeId, int index);
    double generatePDR(MacNodeId combined_nodeId, int index);
    double normalizePDR(double pdr);
    double calculateValueFunction(double rssi, double minDistance, double towerLoad);
    int chooseAction(int state, const vector<vector<double>> &policy);
    int getNextState(int state, int action);
    RLDecision actorCriticSARSA(MacNodeId combined_nodeId);
    RLDecision callAcSarsaRL(MacNodeId combined_nodeId);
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

    std::string AcSarsaRL_filePath = "/home/mason/Research/Project_MultiRAT_TS_Original/simu5G/src/DataFiles/";
};

#endif /* STACK_IP2NIC_ACSARSARL_H_ */
