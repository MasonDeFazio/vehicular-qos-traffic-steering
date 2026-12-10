/*
 * FederatedServer.cc
 *
 *  Created on: Jun 9, 2026
 *      Author: mason
 */

#include "FederatedServer.h"
#include <cmath>
#include <fstream>
#include <iostream>
#include <algorithm>

const int ACTION_STAY = 0;
const int ACTION_SWITCH = 1;

std::ofstream policyFile;

Define_Module(FederatedServer);

void FederatedServer::initialize()
{

    for (int clusterId = 0;
         clusterId < NUM_CLUSTERS;
         ++clusterId)
    {
        globalVByCluster[clusterId] =
            std::vector<double>(
                NUM_STATES,
                0.0
            );

        globalPolicyByCluster[clusterId] =
            std::vector<std::vector<double>>(
                NUM_STATES,
                std::vector<double>(2, 0.5)
            );

        momentumVByCluster[clusterId] =
            std::vector<double>(
                NUM_STATES,
                0.0
            );

        momentumPStayByCluster[clusterId] =
            std::vector<double>(
                NUM_STATES,
                0.0
            );
    }



    //Debug File
    flFile.open("fl_rounds.csv");

    flFile << "cluster,round,time,numModels";

    for (int s = 0; s < NUM_STATES; ++s) {
        flFile << ",V" << s;
        flFile << ",PStay" << s;
    }

    flFile << "\n";

    std::string algorithmType =
            par("networkType").stdstringValue();

    std::string seed =
        getEnvir()->getConfig()->getConfigValue("seed-set");

    std::string rep =
        getEnvir()->getConfigEx()->getVariable("repetition");

    std::string map =
        par("mapName").stdstringValue();

    std::string folder =
        basePath +
        map + "/" +
        algorithmType + "/" +
        seed + "/";



    std::string filename =
        folder +
        algorithmType +
        "_policy_disagreement_" +
        seed + "_" +
        rep +
        ".csv";

    policyFile.open(filename);

    policyFile
        << "cluster,"
        << "round,"
        << "time,"
        << "ueId,"
        << "state,"
        << "samples,"
        << "V,"
        << "pStay\n";


    if (algorithmType == "QTS-AS-AAW") {

        std::string aawFilename =
                folder +
                algorithmType +
                "_aaw_weights_" +
                seed + "_" +
                rep +
                ".csv";

        aawFile.open(aawFilename);

        aawFile
            << "cluster,round,time,ueId,agreement,weight\n";
    }

    // FedPAW weight logging
    if (algorithmType == "QTS-AS-FedPAW") {

        std::string pawFilename =
            folder +
            algorithmType +
            "_paw_weights_" +
            seed + "_" +
            rep +
            ".csv";

        pawFile.open(pawFilename);

        if (!pawFile.is_open()) {
            throw cRuntimeError(
                "Could not open FedPAW weights file"
            );
        }

        pawFile << "round,time,state,MV,MP,WV,WP\n";
    }


    // configure expected clients
    expectedClients = par("expectedClients");

    if (expectedClients <= 0) {
        throw cRuntimeError(
            "FederatedServer expectedClients must be greater than zero"
        );
    }


    aggregationInterval = par("aggregationInterval");

    aggregationTimer = new cMessage("aggregationTimer");
    scheduleAt(simTime() + aggregationInterval, aggregationTimer);


    networkType = par("networkType").stdstringValue();



}

void FederatedServer::finish()
{
    saveGlobalModel();

    if (aggregationTimer != nullptr) {
        cancelAndDelete(aggregationTimer);
        aggregationTimer = nullptr;
    }

    std::cout << "[FL SERVER] completed regional rounds:";

    for (int clusterId = 0;
         clusterId < NUM_CLUSTERS;
         ++clusterId)
    {
        std::cout
            << " cluster=" << clusterId
            << " rounds=" << globalRoundByCluster[clusterId]
            << " waiting="
            << receivedModelsByCluster[clusterId].size();
    }

    std::cout << std::endl;

    if (flFile.is_open()) {
        flFile.close();
    }

    if (policyFile.is_open())
        policyFile.close();

    if (aawFile.is_open())
        aawFile.close();
    if (pawFile.is_open())
        pawFile.close();
}

void FederatedServer::handleMessage(cMessage *msg)
{
    if (msg == aggregationTimer) {

        const int activeClusters =
            networkType == "QTS-AS-RFL"
                ? NUM_CLUSTERS
                : 1;

        for (
            int clusterId = 0;
            clusterId < activeClusters;
            ++clusterId
        ) {
            auto& models =
                receivedModelsByCluster[clusterId];

            if (models.empty()) {
                continue;
            }

            if (
                networkType == "QTS-AS-FL" ||
                networkType == "QTS-AS-RFL"
            ) {
                runFedAvg(clusterId);
            }
            else if (networkType == "QTS-AS-AAW") {
                runFedAAW(clusterId);
            }
            else if (networkType == "QTS-AS-FedPAW") {
                runFedPAW(clusterId);
            }
            else {
                throw cRuntimeError(
                    "Unsupported FL networkType='%s'",
                    networkType.c_str()
                );
            }

            models.clear();
        }

        scheduleAt(
            simTime() + aggregationInterval,
            aggregationTimer
        );

        return;
    }

    int ueId = (int)msg->par("ueId");
    int numSamples = (int)msg->par("numSamples");
    int numStates = (int)msg->par("numStates");
    int clusterId = static_cast<int>(msg->par("clusterId"));


    if (
        clusterId < 0 ||
        clusterId >= NUM_CLUSTERS
    ) {
        throw cRuntimeError(
            "Invalid FL clusterId=%d from UE=%d",
            clusterId,
            ueId
        );
    }

    std::cout << "[FL SERVER] received update"
              << " UE=" << ueId
              << " cluster=" << clusterId
              << " time=" << simTime()
              << " current batch="
              << receivedModelsByCluster[clusterId].size() + 1
              << std::endl;

    std::vector<double> V(numStates, 0.0);
    std::vector<std::vector<double>> policy(
        numStates,
        std::vector<double>(2, 0.0)
    );
    std::vector<long> stateSamples(numStates, 0);

    for (int s = 0; s < numStates; s++) {
        V[s] = (double)msg->par(("V" + std::to_string(s)).c_str());
        policy[s][0] = (double)msg->par(("PStay" + std::to_string(s)).c_str());
        policy[s][1] = (double)msg->par(("PSwitch" + std::to_string(s)).c_str());
        stateSamples[s] =
                static_cast<long>(
                    static_cast<double>(
                        msg->par(
                            ("Samples" + std::to_string(s)).c_str()
                        )
                    )
                );
    }

/*    std::cout << "\n[FL SERVER] Received full update from UE="
              << ueId
              << " samples=" << numSamples
              << std::endl;

    for (int s = 0; s < numStates; s++) {
        std::cout << "State " << s
                  << " V=" << V[s]
                  << " P_STAY=" << policy[s][0]
                  << " P_SWITCH=" << policy[s][1]
                  << std::endl;
    }*/

    ReceivedModel model;

    model.ueId = ueId;
    model.numSamples = numSamples;
    model.V = V;
    model.policy = policy;
    model.stateSamples = stateSamples;

    receivedModelsByCluster[clusterId][ueId] =
        model;



    //Wait until there are enough clients
/*    if ((int)receivedModels.size() >= expectedClients) {
        //Run aggregation
        runFedAvg();
        receivedModels.clear();
    }*/

    delete msg;
}


/*void FederatedServer::runFedAvg()
{
    int numStates = receivedModels[0].V.size();

    // global V and P
    std::vector<double> globalV(numStates, 0.0);
    std::vector<std::vector<double>> globalPolicy(
        numStates,
        std::vector<double>(2, 0.0)
    );
    // count contributors
    std::vector<int> contributors(numStates, 0);

    for (auto &m : receivedModels) {
        for (int s = 0; s < numStates; s++) {

            // only average states that were actually learned
            if (std::abs(m.V[s]) > 1e-9) {
                globalV[s] += m.V[s];
                globalPolicy[s][0] += m.policy[s][0];
                globalPolicy[s][1] += m.policy[s][1];
                contributors[s]++;
            }
        }
    }

    //std::cout << "\n[FL SERVER FedAvg] GLOBAL MODEL\n";

    for (int s = 0; s < numStates; s++) {
        if (contributors[s] > 0) {
            globalV[s] /= contributors[s];
            globalPolicy[s][0] /= contributors[s];
            globalPolicy[s][1] /= contributors[s];
        }
        else {
            globalV[s] = 0.0;
            globalPolicy[s][0] = 0.5;
            globalPolicy[s][1] = 0.5;
        }



        std::cout << "State " << s
                  << " GlobalV=" << globalV[s]
                  << " P_STAY=" << globalPolicy[s][0]
                  << " P_SWITCH=" << globalPolicy[s][1]
                  << " contributors=" << contributors[s]
                  << std::endl;
    }

    this->globalV = globalV;
    this->globalPolicy = globalPolicy;
    this->globalReady = true;
    this->globalRound++;


    //File write
    flFile << globalRound
           << "," << simTime().dbl()
           << "," << receivedModels.size();

    for (int s = 0; s < globalV.size(); s++) {
        flFile << "," << globalV[s];
        flFile << "," << globalPolicy[s][0];
    }

    flFile << "\n";

}*/

/*void FederatedServer::runStateFedAvg()
{
    std::cout << "\n==============================\n";
    std::cout << "RUNNING FEDAVG\n";
    std::cout << "time = " << simTime() << "\n";
    std::cout << "receivedModels = " << receivedModels.size() << "\n";
    std::cout << "expectedClients = " << expectedClients << "\n";
    std::cout << "==============================\n";

    if (receivedModels.empty())
        return;

    const int numStates =
        static_cast<int>(receivedModels.begin()->second.V.size());

    // Begin from the previous global model.
    // States with no new contributors remain unchanged.
    std::vector<double> newGlobalV = globalV;

    std::vector<std::vector<double>> newGlobalPolicy =
        globalPolicy;

    for (int s = 0; s < numStates; s++) {
        double weightedV = 0.0;
        double weightedPStay = 0.0;
        double totalStateSamples = 0.0;
        int contributors = 0;

        for (const auto& entry : receivedModels) {
            const ReceivedModel& model = entry.second;
            if (
                s >= static_cast<int>(
                    model.stateSamples.size()
                )
            ) {
                continue;
            }

            const long samples =
                model.stateSamples[s];

            if (samples <= 0)
                continue;

            const double weight =
                static_cast<double>(samples);

            weightedV +=
                weight * model.V[s];

            weightedPStay +=
                weight *
                model.policy[s][ACTION_STAY];

            totalStateSamples += weight;
            contributors++;
        }

        if (totalStateSamples > 0.0) {
            newGlobalV[s] =
                weightedV / totalStateSamples;

            double pStay =
                weightedPStay / totalStateSamples;

            pStay = std::min(
                0.95,
                std::max(0.05, pStay)
            );

            newGlobalPolicy[s][ACTION_STAY] =
                pStay;

            newGlobalPolicy[s][ACTION_SWITCH] =
                1.0 - pStay;
        }

        // Otherwise retain this state's previous global values.

        EV_INFO
            << "FL state=" << s
            << " contributors=" << contributors
            << " samples=" << totalStateSamples
            << " V=" << newGlobalV[s]
            << " pStay="
            << newGlobalPolicy[s][ACTION_STAY]
            << endl;
    }

    globalV = newGlobalV;
    globalPolicy = newGlobalPolicy;

    globalReady = true;
    globalRound++;

    flFile
        << globalRound
        << "," << simTime().dbl()
        << "," << receivedModels.size();

    for (int s = 0; s < numStates; s++) {
        flFile
            << "," << globalV[s]
            << "," << globalPolicy[s][ACTION_STAY];
    }

    flFile << "\n";
}*/

/*void FederatedServer::runStateFedAvg()
{
    if (receivedModels.empty()) {
        EV_WARN << "[FedAvgM] No client models received.\n";
        return;
    }

    const int numStates = static_cast<int>(globalV.size());

    // Ordinary equal-client FedAvg result for this round
    std::vector<double> averageV = globalV;

    std::vector<std::vector<double>> averagePolicy =
        globalPolicy;

    for (int s = 0; s < numStates; ++s) {

        double sumV = 0.0;
        double sumPStay = 0.0;
        int contributingClients = 0;

        for (const auto& entry : receivedModels) {

            const ReceivedModel& model = entry.second;

            if (
                s >= static_cast<int>(model.V.size()) ||
                s >= static_cast<int>(model.policy.size()) ||
                s >= static_cast<int>(model.stateSamples.size())
            ) {
                continue;
            }

            // Ignore states that this client did not visit
            if (model.stateSamples[s] <= 0) {
                continue;
            }

            sumV += model.V[s];
            sumPStay += model.policy[s][ACTION_STAY];
            contributingClients++;
        }

        if (contributingClients > 0) {

            averageV[s] =
                sumV / static_cast<double>(contributingClients);

            averagePolicy[s][ACTION_STAY] =
                sumPStay /
                static_cast<double>(contributingClients);

            averagePolicy[s][ACTION_STAY] =
                std::max(
                    0.05,
                    std::min(
                        0.95,
                        averagePolicy[s][ACTION_STAY]
                    )
                );

            averagePolicy[s][ACTION_SWITCH] =
                1.0 - averagePolicy[s][ACTION_STAY];
        }

        // If nobody contributed, averageV and averagePolicy
        // retain the previous global state.
    }

    // Apply server momentum
    for (int s = 0; s < numStates; ++s) {

        // Difference between this round's average and
        // the previous global model
        double deltaV =
            averageV[s] - globalV[s];

        double deltaPStay =
            averagePolicy[s][ACTION_STAY] -
            globalPolicy[s][ACTION_STAY];

        // Momentum update
        momentumV[s] =
            serverMomentumBeta * momentumV[s] +
            deltaV;

        momentumPStay[s] =
            serverMomentumBeta * momentumPStay[s] +
            deltaPStay;

        // Update global model
        globalV[s] +=
            serverLearningRate * momentumV[s];

        double pStay =
            globalPolicy[s][ACTION_STAY] +
            serverLearningRate * momentumPStay[s];

        pStay = std::max(
            0.05,
            std::min(0.95, pStay)
        );

        globalPolicy[s][ACTION_STAY] = pStay;
        globalPolicy[s][ACTION_SWITCH] = 1.0 - pStay;
    }

    globalReady = true;
    globalRound++;

    EV_INFO << "[FedAvgM] Completed global round "
            << globalRound
            << " using "
            << receivedModels.size()
            << " clients, beta="
            << serverMomentumBeta
            << "\n";

    flFile
        << globalRound
        << "," << simTime().dbl()
        << "," << receivedModels.size();

    for (int s = 0; s < numStates; ++s) {
        flFile
            << "," << globalV[s]
            << "," << globalPolicy[s][ACTION_STAY];
    }

    flFile << "\n";
}*/

void FederatedServer::runFedAvg(int clusterId)
{
    auto& receivedModels =
        receivedModelsByCluster[clusterId];

    auto& globalV =
        globalVByCluster[clusterId];

    auto& globalPolicy =
        globalPolicyByCluster[clusterId];

    int& globalRound =
        globalRoundByCluster[clusterId];

    bool& globalReady =
        globalReadyByCluster[clusterId];

    if (receivedModels.empty()) {
        EV_WARN << "[FedAvg] No models for cluster="
                << clusterId
                << "\n";

        return;
    }

    if (receivedModels.empty()) {
        EV_WARN << "[FedAvg] No client models received.\n";
        return;
    }

    const int numStates = globalV.size();

    //--------------------------------------
    // Log every local model BEFORE FedAvg
    //--------------------------------------

    for (const auto& entry : receivedModels)
    {
        const ReceivedModel& model = entry.second;

        for (int s = 0; s < numStates; ++s)
        {
            if (model.stateSamples[s] <= 0)
                continue;

            policyFile
                << clusterId << ","
                << globalRound + 1 << ","
                << simTime().dbl() << ","
                << model.ueId << ","
                << s << ","
                << model.stateSamples[s] << ","
                << model.V[s] << ","
                << model.policy[s][ACTION_STAY]
                << "\n";
        }
    }

    std::vector<double> newGlobalV(numStates, 0.0);
    std::vector<std::vector<double>> newGlobalPolicy(
        numStates,
        std::vector<double>(2, 0.5)
    );

    for (int s = 0; s < numStates; ++s) {
        double sumV = 0.0;
        double sumPStay = 0.0;
        int contributingClients = 0;

        for (const auto& entry : receivedModels) {
            const ReceivedModel& model = entry.second;

            if (s >= static_cast<int>(model.V.size()) ||
                s >= static_cast<int>(model.policy.size()) ||
                s >= static_cast<int>(model.stateSamples.size())) {
                continue;
            }

            // Do not average an unvisited/default state.
            if (model.stateSamples[s] <= 0) {
                continue;
            }

            // Pure FedAvg: every contributing vehicle has equal weight.
            sumV += model.V[s];
            sumPStay += model.policy[s][ACTION_STAY];
            contributingClients++;
        }

        if (contributingClients > 0) {
            newGlobalV[s] =
                sumV / static_cast<double>(contributingClients);

            double pStay =
                sumPStay / static_cast<double>(contributingClients);

            pStay = std::max(0.05, std::min(0.95, pStay));

            newGlobalPolicy[s][ACTION_STAY] = pStay;
            newGlobalPolicy[s][ACTION_SWITCH] = 1.0 - pStay;
        }
        else if (globalReady) {
            // Preserve the previous global state if nobody trained it.
            newGlobalV[s] = globalV[s];
            newGlobalPolicy[s] = globalPolicy[s];
        }
        else {
            newGlobalV[s] = 0.0;
            newGlobalPolicy[s][ACTION_STAY] = 0.5;
            newGlobalPolicy[s][ACTION_SWITCH] = 0.5;
        }
    }

    globalV = newGlobalV;
    globalPolicy = newGlobalPolicy;
    globalReady = true;
    globalRound++;

    EV_INFO << "[FedAvg] Completed cluster="
            << clusterId
            << " round="
            << globalRound
            << " using "
            << receivedModels.size()
            << " clients.\n";

    flFile
        << clusterId
        << "," << globalRound
        << "," << simTime().dbl()
        << "," << receivedModels.size();

    for (int s = 0; s < numStates; ++s) {
        flFile
            << "," << globalV[s]
            << "," << globalPolicy[s][ACTION_STAY];
    }

    flFile << "\n";


}


void FederatedServer::saveGlobalModel()
{
    std::string algorithmType =
        par("networkType").stdstringValue();

    if (
        algorithmType != "QTS-AS-FL" &&
        algorithmType != "QTS-AS-RFL" &&
        algorithmType != "QTS-AS-AAW" &&
        algorithmType != "QTS-AS-FedPAW"
    ) {
        return;
    }

    std::string seed =
        getEnvir()->getConfig()->getConfigValue(
            "seed-set"
        );

    std::string rep =
        getEnvir()->getConfigEx()->getVariable(
            "repetition"
        );

    std::string map =
        par("mapName").stdstringValue();

    std::string folder =
        basePath +
        map + "/" +
        algorithmType + "/" +
        seed + "/";

    const int clustersToSave =
        algorithmType == "QTS-AS-RFL"
            ? NUM_CLUSTERS
            : 1;

    for (
        int clusterId = 0;
        clusterId < clustersToSave;
        ++clusterId
    ) {
        std::string filename =
            folder +
            algorithmType +
            "_global_model_cluster" +
            std::to_string(clusterId) +
            "_" +
            seed + "_" +
            rep +
            ".csv";

        std::ofstream modelFile(filename);

        if (!modelFile.is_open()) {
            std::cout
                << "FILE ERROR GLOBAL MODEL"
                << " cluster=" << clusterId
                << " filename=" << filename
                << std::endl;

            continue;
        }

        modelFile
            << "cluster,state,V,pStay,pSwitch\n";

        for (
            int state = 0;
            state < NUM_STATES;
            ++state
        ) {
            modelFile
                << clusterId << ","
                << state << ","
                << globalVByCluster[clusterId][state]
                << ","
                << globalPolicyByCluster
                    [clusterId]
                    [state]
                    [ACTION_STAY]
                << ","
                << globalPolicyByCluster
                    [clusterId]
                    [state]
                    [ACTION_SWITCH]
                << "\n";
        }

        modelFile.close();

        std::cout
            << "CLOSED GLOBAL MODEL"
            << " cluster=" << clusterId
            << " filename=" << filename
            << std::endl;
    }
}




// ==========================================
// FedPAW aggregation
// ==========================================

void FederatedServer::runFedPAW(int clusterId)
{
    auto& receivedModels =
        receivedModelsByCluster[clusterId];

    if (receivedModels.empty())
        return;

    // ==========================================
    // STEP 1: Global aggregation
    // ==========================================

    runFedAvg(clusterId);

    const auto& globalV =
        globalVByCluster[clusterId];

    const auto& globalPolicy =
        globalPolicyByCluster[clusterId];

    int globalRound =
        globalRoundByCluster[clusterId];

    const int numStates = globalV.size();

    // Parameter disagreement
    std::vector<double> MV(numStates, 0.0);
    std::vector<double> MP(numStates, 0.0);

    // Personalization weights
    std::vector<double> WV(numStates, 0.0);
    std::vector<double> WP(numStates, 0.0);

    // ==========================================
    // STEP 2: Calculate parameter disagreement
    // Paper Equation (6)
    // ==========================================

    if (globalRound >= fedPAWStartRound)
    {
        for (int s = 0; s < numStates; ++s)
        {
            double totalSamples = 0.0;

            for (const auto& entry : receivedModels)
            {
                const ReceivedModel& model =
                    entry.second;

                if (model.stateSamples[s] <= 0)
                    continue;

                double samples =
                    model.stateSamples[s];

                double diffV =
                    model.V[s] - globalV[s];

                double diffP =
                    model.policy[s][ACTION_STAY]
                    - globalPolicy[s][ACTION_STAY];

                MV[s] += samples * diffV * diffV;
                MP[s] += samples * diffP * diffP;

                totalSamples += samples;
            }

            if (totalSamples > 0.0)
            {
                MV[s] /= totalSamples;
                MP[s] /= totalSamples;
            }
        }

        // ======================================
        // STEP 3: Min-max normalization
        // Paper Equation (7)
        // ======================================

        double minV =
            *std::min_element(MV.begin(), MV.end());

        double maxV =
            *std::max_element(MV.begin(), MV.end());

        double minP =
            *std::min_element(MP.begin(), MP.end());

        double maxP =
            *std::max_element(MP.begin(), MP.end());

        for (int s = 0; s < numStates; ++s)
        {
            if (maxV - minV > 1e-12)
            {
                WV[s] =
                    (MV[s] - minV) / (maxV - minV);
            }

            if (maxP - minP > 1e-12)
            {
                WP[s] =
                    (MP[s] - minP) / (maxP - minP);
            }
        }
    }

    // ==========================================
    // STEP 4: Generate personalized models
    // Paper Equation (4)
    // ==========================================
    // Log FedPAW disagreement and personalization weights
    if (pawFile.is_open())
    {
        for (int s = 0; s < numStates; ++s)
        {
            pawFile
                << globalRound << ","
                << simTime().dbl() << ","
                << s << ","
                << MV[s] << ","
                << MP[s] << ","
                << WV[s] << ","
                << WP[s] << "\n";
        }

        pawFile.flush();
    }


    for (const auto& entry : receivedModels)
    {
        const ReceivedModel& local = entry.second;

        PersonalizedModel personalized;

        personalized.V = globalV;
        personalized.policy = globalPolicy;
        personalized.round = globalRound;

        for (int s = 0; s < numStates; ++s)
        {
            // Use global knowledge for unvisited states
            if (local.stateSamples[s] <= 0)
                continue;

            // Personalized critic
            personalized.V[s] =
                globalV[s]
                + WV[s] * (local.V[s] - globalV[s]);

            // Personalized actor
            double pStay =
                globalPolicy[s][ACTION_STAY]
                + WP[s] *
                (
                    local.policy[s][ACTION_STAY]
                    - globalPolicy[s][ACTION_STAY]
                );

            // Preserve existing policy constraints
            pStay = std::max(
                0.05,
                std::min(0.95, pStay)
            );

            personalized.policy[s][ACTION_STAY] =
                pStay;

            personalized.policy[s][ACTION_SWITCH] =
                1.0 - pStay;
        }

        // Store model using vehicle ID
        personalizedModels[local.ueId] =
            personalized;
    }

    // ==========================================
    // STEP 5: Debug logging
    // ==========================================

    EV_INFO << "[FedPAW] Round=" << globalRound
            << " Clients=" << receivedModels.size()
            << " Personalization="
            << (globalRound >= fedPAWStartRound)
            << "\n";
}



void FederatedServer::runFedAAW(int clusterId)
{
    auto& receivedModels =
        receivedModelsByCluster[clusterId];

    auto& globalV =
        globalVByCluster[clusterId];

    auto& globalPolicy =
        globalPolicyByCluster[clusterId];

    int& globalRound =
        globalRoundByCluster[clusterId];

    bool& globalReady =
        globalReadyByCluster[clusterId];


    if (receivedModels.empty()) {
        EV_WARN << "[FedAAW] No models for cluster="
                << clusterId
                << "\n";
        return;
    }


    const int numStates =
        static_cast<int>(globalV.size());


    // -------------------------------------------------
    // Log local models before aggregation
    // -------------------------------------------------

    for (const auto& entry : receivedModels)
    {
        const ReceivedModel& model = entry.second;

        for (int s = 0; s < numStates; ++s)
        {
            if (
                s >= static_cast<int>(model.stateSamples.size()) ||
                model.stateSamples[s] <= 0
            ) {
                continue;
            }

            policyFile
                << clusterId << ","
                << globalRound + 1 << ","
                << simTime().dbl() << ","
                << model.ueId << ","
                << s << ","
                << model.stateSamples[s] << ","
                << model.V[s] << ","
                << model.policy[s][ACTION_STAY]
                << "\n";
        }
    }


    // -------------------------------------------------
    // First global round
    //
    // There is no meaningful previous global model
    // against which to calculate client update
    // directions.
    //
    // Bootstrap using state-sample-weighted FedAvg.
    // -------------------------------------------------

    if (!globalReady)
    {
        EV_INFO
            << "[FedAAW] Bootstrap round using "
            << "state-sample-weighted FedAvg\n";

        std::vector<double>
            newGlobalV(numStates, 0.0);

        std::vector<std::vector<double>>
            newGlobalPolicy(
                numStates,
                std::vector<double>(2, 0.5)
            );


        for (int s = 0; s < numStates; ++s)
        {
            double weightedV = 0.0;
            double weightedPStay = 0.0;
            double totalSamples = 0.0;


            for (const auto& entry : receivedModels)
            {
                const ReceivedModel& model =
                    entry.second;

                if (
                    s >= static_cast<int>(model.V.size()) ||
                    s >= static_cast<int>(model.policy.size()) ||
                    s >= static_cast<int>(
                        model.stateSamples.size()
                    )
                ) {
                    continue;
                }


                long samples =
                    model.stateSamples[s];

                if (samples <= 0)
                    continue;


                double w =
                    static_cast<double>(samples);

                weightedV +=
                    w * model.V[s];

                weightedPStay +=
                    w *
                    model.policy[s][ACTION_STAY];

                totalSamples += w;
            }


            if (totalSamples > 0.0)
            {
                newGlobalV[s] =
                    weightedV / totalSamples;

                double pStay =
                    weightedPStay /
                    totalSamples;

                pStay =
                    std::max(
                        0.05,
                        std::min(0.95, pStay)
                    );

                newGlobalPolicy[s][ACTION_STAY] =
                    pStay;

                newGlobalPolicy[s][ACTION_SWITCH] =
                    1.0 - pStay;
            }
        }


        globalV = newGlobalV;
        globalPolicy = newGlobalPolicy;

        globalReady = true;
        globalRound++;


        flFile
            << clusterId
            << "," << globalRound
            << "," << simTime().dbl()
            << "," << receivedModels.size();

        for (int s = 0; s < numStates; ++s)
        {
            flFile
                << "," << globalV[s]
                << ","
                << globalPolicy[s][ACTION_STAY];
        }

        flFile << "\n";

        return;
    }


    // =================================================
    // STEP 1
    //
    // Construct an update vector for each vehicle:
    //
    // Δ_i =
    // [
    //    V_i - V_global,
    //    PStay_i - PStay_global
    // ]
    //
    // Only states actually visited by that UE are used.
    // =================================================

    struct ClientUpdate
    {
        int ueId;

        const ReceivedModel* model;

        std::vector<double> deltaV;
        std::vector<double> deltaP;

        std::vector<bool> valid;

        double score = 0.0;
        double weight = 0.0;
    };


    std::vector<ClientUpdate> updates;


    for (const auto& entry : receivedModels)
    {
        const ReceivedModel& model =
            entry.second;

        ClientUpdate u;

        u.ueId = model.ueId;
        u.model = &model;

        u.deltaV.assign(numStates, 0.0);
        u.deltaP.assign(numStates, 0.0);
        u.valid.assign(numStates, false);


        for (int s = 0; s < numStates; ++s)
        {
            if (
                s >= static_cast<int>(model.V.size()) ||
                s >= static_cast<int>(model.policy.size()) ||
                s >= static_cast<int>(
                    model.stateSamples.size()
                )
            ) {
                continue;
            }


            if (model.stateSamples[s] <= 0)
                continue;


            u.valid[s] = true;

            u.deltaV[s] =
                model.V[s] -
                globalV[s];

            u.deltaP[s] =
                model.policy[s][ACTION_STAY] -
                globalPolicy[s][ACTION_STAY];
        }


        updates.push_back(u);
    }


    if (updates.empty())
        return;


    // =================================================
    // STEP 2
    //
    // Calculate consensus update direction.
    //
    // This represents the general direction in which
    // the participating vehicles are collectively
    // trying to move the model.
    // =================================================

    std::vector<double>
        consensusV(numStates, 0.0);

    std::vector<double>
        consensusP(numStates, 0.0);

    std::vector<int>
        consensusContributors(numStates, 0);


    for (const ClientUpdate& u : updates)
    {
        for (int s = 0; s < numStates; ++s)
        {
            if (!u.valid[s])
                continue;

            consensusV[s] +=
                u.deltaV[s];

            consensusP[s] +=
                u.deltaP[s];

            consensusContributors[s]++;
        }

    }


    for (int s = 0; s < numStates; ++s)
    {
        if (consensusContributors[s] > 0)
        {
            consensusV[s] /=
                consensusContributors[s];

            consensusP[s] /=
                consensusContributors[s];
        }
    }


    // =================================================
    // STEP 3
    //
    // Give each UE an adaptive agreement score.
    //
    // Cosine similarity:
    //
    //          Δ_i · Δ_consensus
    // sim = --------------------------
    //        ||Δ_i|| ||Δ_consensus||
    //
    // +1 : strongly agrees
    //  0 : unrelated
    // -1 : opposite direction
    // =================================================

    const double EPS = 1e-12;


    for (ClientUpdate& u : updates)
    {
        double dot = 0.0;
        double normClient = 0.0;
        double normConsensus = 0.0;


        for (int s = 0; s < numStates; ++s)
        {
            if (!u.valid[s])
                continue;


            // Critic component
            dot +=
                u.deltaV[s] *
                consensusV[s];

            normClient +=
                u.deltaV[s] *
                u.deltaV[s];

            normConsensus +=
                consensusV[s] *
                consensusV[s];


            // Actor component
            dot +=
                u.deltaP[s] *
                consensusP[s];

            normClient +=
                u.deltaP[s] *
                u.deltaP[s];

            normConsensus +=
                consensusP[s] *
                consensusP[s];
        }


        if (
            normClient <= EPS ||
            normConsensus <= EPS
        )
        {
            // Neutral contribution
            u.score = 0.0;
        }
        else
        {
            u.score =
                dot /
                (
                    std::sqrt(normClient) *
                    std::sqrt(normConsensus)
                );
        }


        // Protect against numerical errors.
        u.score =
            std::max(
                -1.0,
                std::min(1.0, u.score)
            );
    }


    // =================================================
    // STEP 4
    //
    // Convert agreement scores into positive adaptive
    // aggregation weights using softmax.
    //
    // Larger agreement -> larger aggregation weight.
    //
    // temperature controls aggressiveness.
    // =================================================

    const double temperature =
        aawTemperature;


    double weightSum = 0.0;


    for (ClientUpdate& u : updates)
    {
        u.weight =
            std::exp(
                temperature *
                u.score
            );

        weightSum += u.weight;
    }


    if (weightSum <= EPS)
    {
        const double equalWeight =
            1.0 /
            static_cast<double>(updates.size());

        for (ClientUpdate& u : updates)
            u.weight = equalWeight;
    }
    else
    {
        for (ClientUpdate& u : updates)
            u.weight /= weightSum;
    }





    // Debug output.
    for (const ClientUpdate& u : updates)
    {
        aawFile
            << clusterId << ","
            << globalRound + 1 << ","
            << simTime().dbl() << ","
            << u.ueId << ","
            << u.score << ","
            << u.weight
            << "\n";
    }


    // =================================================
    // STEP 5
    //
    // State-wise adaptive aggregation.
    //
    // Important:
    // A vehicle that did NOT visit state s must have
    // zero influence over that state's global model.
    //
    // Therefore adaptive weights are renormalized
    // separately for every state.
    // =================================================

    std::vector<double>
        newGlobalV = globalV;

    std::vector<std::vector<double>>
        newGlobalPolicy = globalPolicy;


    for (int s = 0; s < numStates; ++s)
    {
        double weightedV = 0.0;
        double weightedPStay = 0.0;

        double stateWeightSum = 0.0;

        int contributors = 0;


        for (const ClientUpdate& u : updates)
        {
            if (!u.valid[s])
                continue;


            double w = u.weight;


            weightedV +=
                w *
                u.model->V[s];

            weightedPStay +=
                w *
                u.model->policy[s][ACTION_STAY];

            stateWeightSum += w;

            contributors++;
        }


        if (stateWeightSum > EPS)
        {
            newGlobalV[s] =
                weightedV /
                stateWeightSum;


            double pStay =
                weightedPStay /
                stateWeightSum;


            pStay =
                std::max(
                    0.05,
                    std::min(0.95, pStay)
                );


            newGlobalPolicy[s][ACTION_STAY] =
                pStay;

            newGlobalPolicy[s][ACTION_SWITCH] =
                1.0 - pStay;
        }


        EV_INFO
            << "[FedAAW] state="
            << s
            << " contributors="
            << contributors
            << " V="
            << newGlobalV[s]
            << " pStay="
            << newGlobalPolicy[s][ACTION_STAY]
            << "\n";
    }


    // =================================================
    // STEP 6
    // Commit global model.
    // =================================================

    globalV = newGlobalV;
    globalPolicy = newGlobalPolicy;

    globalReady = true;
    globalRound++;


    EV_INFO
        << "[FedAAW] Completed cluster="
        << clusterId
        << " round="
        << globalRound
        << " using "
        << updates.size()
        << " clients.\n";


    // Existing global-model logging.
    flFile
        << clusterId
        << "," << globalRound
        << "," << simTime().dbl()
        << "," << receivedModels.size();


    for (int s = 0; s < numStates; ++s)
    {
        flFile
            << "," << globalV[s]
            << ","
            << globalPolicy[s][ACTION_STAY];
    }


    flFile << "\n";
}


const std::vector<double>&
FederatedServer::getGlobalV(int clusterId) const
{
    if (
        clusterId < 0 ||
        clusterId >= NUM_CLUSTERS
    ) {
        throw cRuntimeError(
            "getGlobalV invalid clusterId=%d",
            clusterId
        );
    }

    return globalVByCluster[clusterId];
}

const std::vector<std::vector<double>>&
FederatedServer::getGlobalPolicy(int clusterId) const
{
    if (
        clusterId < 0 ||
        clusterId >= NUM_CLUSTERS
    ) {
        throw cRuntimeError(
            "getGlobalPolicy invalid clusterId=%d",
            clusterId
        );
    }

    return globalPolicyByCluster[clusterId];
}

bool FederatedServer::hasGlobalModel(int clusterId) const
{
    if (
        clusterId < 0 ||
        clusterId >= NUM_CLUSTERS
    ) {
        return false;
    }

    return globalReadyByCluster[clusterId];
}

int FederatedServer::getGlobalRound(int clusterId) const
{
    if (
        clusterId < 0 ||
        clusterId >= NUM_CLUSTERS
    ) {
        return 0;
    }

    return globalRoundByCluster[clusterId];
}


// ==========================================
// FedPAW personalized model getters
// ==========================================

bool FederatedServer::hasPersonalizedModel(int ueId) const
{
    return personalizedModels.count(ueId) > 0;
}

const std::vector<double>&
FederatedServer::getPersonalizedV(int ueId) const
{
    return personalizedModels.at(ueId).V;
}

const std::vector<std::vector<double>>&
FederatedServer::getPersonalizedPolicy(int ueId) const
{
    return personalizedModels.at(ueId).policy;
}

int FederatedServer::getPersonalizedRound(int ueId) const
{
    if (!hasPersonalizedModel(ueId))
        return 0;

    return personalizedModels.at(ueId).round;
}




