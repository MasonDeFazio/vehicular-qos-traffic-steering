/*
 * FederatedServer.h
 *
 *  Created on: Jun 9, 2026
 *      Author: mason
 */

#pragma once

#include <omnetpp.h>
#include <vector>
#include <fstream>
#include <unordered_map>
#include <array>
#include <deque>

using namespace omnetpp;

class FederatedServer : public cSimpleModule
{
  protected:

    std::string networkType;

    // FedAvg server momentum
    double serverMomentumBeta = 0.9;
    double serverLearningRate = 0.1;


    std::ofstream flFile;

    std::ofstream aawFile;

    std::ofstream communicationFile;

    // Communication counters
    long uploadedParameters = 0;
    long fullModelParameters = 0;

    std::string basePath =
                "/home/mason/Research/Project_MultiRAT_TS_USRA/simu5G/simulations/NR/MultiRATHO_v5/results/";
    std::ofstream globalModelFile;

    //int globalRound = 0;

    int updatesReceived = 0;

    // configure with seed #
    int expectedClients = 0;

    static constexpr int NUM_STATES = 16;

    struct ReceivedModel {
        int ueId;
        int numSamples;

        std::vector<double> V;
        std::vector<std::vector<double>> policy;
        std::vector<long> stateSamples;

        // FedAGL parameter availability
        std::vector<bool> hasV;
        std::vector<bool> hasPolicy;
    };

    cMessage *aggregationTimer = nullptr;
    simtime_t aggregationInterval;

    //std::unordered_map<int, ReceivedModel> receivedModels;

    //std::vector<double> globalV;
    //std::vector<std::vector<double>> globalPolicy;


    //bool globalReady = false;


    static constexpr int NUM_CLUSTERS = 2;

    // FedAGL configuration
    double aglPhi = 0.1;
    int aglWindowSize = 5;
    int aglMaxFreeze = 5;

    // Information for each model parameter
    struct AGLParameter {
        std::deque<double> history;
        int freezeDuration = 0;
        int freezeRemaining = 0;
    };

    // Critic parameters
    std::array<
        std::array<AGLParameter, NUM_STATES>,
        NUM_CLUSTERS
    > aglV;

    // Actor parameters
    std::array<
        std::array<AGLParameter, NUM_STATES>,
        NUM_CLUSTERS
    > aglPolicy;

    std::array<
        std::unordered_map<int, ReceivedModel>,
        NUM_CLUSTERS
    > receivedModelsByCluster;

    std::array<
        std::vector<double>,
        NUM_CLUSTERS
    > globalVByCluster;

    std::array<
        std::vector<std::vector<double>>,
        NUM_CLUSTERS
    > globalPolicyByCluster;

    std::array<int, NUM_CLUSTERS>
        globalRoundByCluster = {0, 0};

    std::array<bool, NUM_CLUSTERS>
        globalReadyByCluster = {false, false};

    std::array<std::vector<double>, NUM_CLUSTERS>
        momentumVByCluster;

    std::array<std::vector<double>, NUM_CLUSTERS>
        momentumPStayByCluster;


    virtual void initialize() override;
    virtual void finish() override;
    virtual void handleMessage(cMessage *msg) override;
    void runFedAvg(int clusterId);
    void runFedAAW(int clusterId);
    double calculateDisturbance(
        const std::deque<double>& history
    );

    double updateAGLParameter(
        AGLParameter& parameter,
        double oldValue,
        double newValue,
        bool hasContributors
    );
    double aawTemperature = 2.0;
    //void runStateFedAvg(int clusterId);
    void saveGlobalModel();


  public:
    bool isVFrozen(int clusterId, int state) const;

    bool isPolicyFrozen(int clusterId, int state) const;


    const std::vector<double>&
    getGlobalV(int clusterId) const;

    const std::vector<std::vector<double>>&
    getGlobalPolicy(int clusterId) const;

    bool hasGlobalModel(int clusterId) const;

    int getGlobalRound(int clusterId) const;


};
