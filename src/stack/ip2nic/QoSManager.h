/*
 * QoSManager.h
 *
 *  Created on: Jan 14, 2026
 *      Author: mason
 */


#pragma once

#include <deque>
#include <unordered_map>
#include <unordered_map>
#include <omnetpp.h>
#include "common/LteCommon.h"   // MacNodeId

class QoSManager : public omnetpp::cSimpleModule
{
  protected:


    //packetId to RAT used
    std::map<std::pair<MacNodeId, int>, int> packetRatMap;

    //instentanious latency [ueId][rat]
    std::unordered_map<MacNodeId,
        std::unordered_map<int, double>> latencyByRat;

    //Windowed PDR
    int maxPdrWindow = 100;
    std::unordered_map<MacNodeId, std::deque<int>> recentPdrWindow;

    std::map<int, long> ratPacketsObserved;
    std::map<int, long> ratPacketsAccepted;
    std::map<int, long> ratArtificialDrops;

    //Windowed Load
    int maxLoadWindow = 100;
    std::deque<int> recentRatPackets;


    //Testing
    std::vector<double> lteLatencies;
    std::vector<double> nrLatencies;

    std::vector<double> ltePdr;
    std::vector<double> nrPdr;

    std::ofstream violationFile;
    std::ofstream networkConditionFile;

    std::string basePath =
            "/home/mason/Research/Project_MultiRAT_TS_USRA/simu5G/simulations/NR/MultiRATHO_v5/results/";


    // configurable pdr loss
    double extraLoss5G;
    double extraLoss4G;


    virtual void initialize() override;

  public:

    void onPacketReceived(MacNodeId ueId, int tos, double latencySec, int packetId);
    void onPacketSent(MacNodeId ueId, inet::simtime_t sendTime, int chunkId, int usedRat);

    double getPdr(MacNodeId ueId) const;
    double getLatency(MacNodeId ueId, int usedRat) const;
    double getRatLoad(int rat) const;

    struct QoSTarget {
        double latency;
        double pdr;
        double load;
    };

    std::vector<QoSTarget> tosTargets;

    QoSTarget getTargetForTos(int tos) const;

};
