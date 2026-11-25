/*
 * QoSManager.cc
 *
 *  Created on: Jan 14, 2026
 *      Author: mason
 */
#include "stack/ip2nic/QoSManager.h"



Define_Module(QoSManager);

std::vector<double> parseList(const char* str)
{
    std::vector<double> values;
    std::stringstream ss(str);
    std::string item;

    while (std::getline(ss, item, ',')) {
        values.push_back(std::stod(item));
    }

    return values;
}

void QoSManager::initialize()
{
    //read network type
    std::string algorithmType = par("networkType").stdstringValue();
    std::string seed = inet::getEnvir()->getConfig()->getConfigValue("seed-set");
    std::string rep = inet::getEnvir()->getConfigEx()->getVariable("repetition");
    std::string map = par("mapName").stdstringValue();
    //read loss injections
    extraLoss5G = par("extraLoss5G").doubleValue();
    extraLoss4G = par("extraLoss4G").doubleValue();




    violationFile.open(basePath + map + "/" + algorithmType + "/" + seed + "/" +  algorithmType + "_QoS_violations_" + seed + "_" + rep + ".csv");


    networkConditionFile.open(basePath + map + "/" + algorithmType + "/" + seed + "/" + algorithmType + "_net_cond_" + seed + "_" + rep + ".csv");




    auto lat = parseList(par("latencyTargets").stringValue());
    auto pdr = parseList(par("pdrTargets").stringValue());
    auto load = parseList(par("loadTargets").stringValue());

    for (int i = 0; i < lat.size(); i++) {
        QoSTarget t;
        t.latency = lat[i];
        t.pdr = pdr[i];
        t.load = load[i];

        tosTargets.push_back(t);
    }

}



void QoSManager::finish()
{
    // Write results to files
    violationFile
        << "tos,totalPackets,violatedPackets,"
        << "latencyViolations,pdrViolations,"
        << "loadViolations,totalViolations,violationRate\n";

    for (int tos = 1; tos <= 7; tos++) {

        const auto& s = qosStats[tos];

        double rate = s.totalPackets > 0
            ? 100.0 * s.violatedPackets / s.totalPackets
            : 0.0;

        violationFile
            << tos << ","
            << s.totalPackets << ","
            << s.violatedPackets << ","
            << s.latencyViolations << ","
            << s.pdrViolations << ","
            << s.loadViolations << ","
            << s.totalViolations << ","
            << rate << "\n";
    }

    violationFile.close();




    // Write aggregated network conditions
    networkConditionFile
        << "tos,rat,latency,pdr,load,count\n";

    for (int tos = 1; tos <= 7; tos++) {

        for (int rat = 0; rat < 2; rat++) {

            const auto& s = netStats[tos][rat];

            if (s.count == 0)
                continue;

            networkConditionFile
                << tos << ","
                << rat << ","
                << s.latencySum / s.count << ","
                << s.pdrSum / s.count << ","
                << s.loadSum / s.count << ","
                << s.count << "\n";
        }
    }

    networkConditionFile.close();
}


/*
 * Called pessimistically from IP2Nic when a packet is SENT
 * (assume loss until proven otherwise)
 */
void QoSManager::onPacketSent(MacNodeId ueId, inet::simtime_t sendTime, int packetId, int usedRat)
{

    if (ueId < 0) return;


    // Store which RAT this packet used
    packetRatMap[{ueId, packetId}] = usedRat;

    //PDR WINDOW
    //push 0 for not received yet (pessimistic)
    recentPdrWindow[ueId].push_back(0);

    if ((int)recentPdrWindow[ueId].size() > maxPdrWindow) {
        recentPdrWindow[ueId].pop_front();
    }

    //LOAD WINDOW
    //push type of rat to load stack
    recentRatPackets.push_back(usedRat);
    //move window
    if ((int)recentRatPackets.size() > maxLoadWindow) {
        recentRatPackets.pop_front();
    }
}

double getAverage(const std::vector<double>& values)
{
    if (values.empty())
        return 0.0;

    double sum = 0.0;

    for (double v : values)
        sum += v;

    return sum / values.size();
}



void QoSManager::onPacketReceived(MacNodeId ueId, int tos, double latencySec, int packetId)
{
    if (ueId < 0) return;

    auto key = std::make_pair(ueId, packetId);
    int usedRat = -1;
    auto ratIt = packetRatMap.find(key);

    if (ratIt != packetRatMap.end()) {
        usedRat = ratIt->second;

        // instantaneous latency for this UE/RAT
        latencyByRat[ueId][usedRat] = latencySec;

        //per rat latencies
        if(usedRat == 0){
            nrLatencies.push_back(latencySec);
        }
        if(usedRat == 1){
            lteLatencies.push_back(latencySec);
        }


        packetRatMap.erase(ratIt);
    }


    // 5% independent artificial 4G loss
    bool artificialDrop = false;

    double extraLoss = 0.0;

    if (usedRat == 0) {          // 0 = 5G
        extraLoss = extraLoss5G;
    }
    else if (usedRat == 1) {     // 1 = 4G
        extraLoss = extraLoss4G;
    }

    if (uniform(0, 1) < extraLoss) {
        artificialDrop = true;
    }


    if (!artificialDrop) {
        auto &window = recentPdrWindow[ueId];

        for (auto it = window.rbegin(); it != window.rend(); ++it) {
            if (*it == 0) {
                *it = 1;
                break;
            }
        }
    }

    // Diagnostic counters by RAT
    if (usedRat == 0 || usedRat == 1) {
        ratPacketsObserved[usedRat]++;

        if (artificialDrop) {
            ratArtificialDrops[usedRat]++;
        }
        else {
            ratPacketsAccepted[usedRat]++;
        }
    }
    double ratPdr = 0.5;

    if (usedRat == 0 || usedRat == 1) {
        long observed = ratPacketsObserved[usedRat];

        if (observed > 0) {
            ratPdr =
                static_cast<double>(ratPacketsAccepted[usedRat])
                / static_cast<double>(observed);
        }
    }


    //Here we know used rat, tos, the latency, pdr, and load
    //So mark violations and Net condition

    //get targets
    auto target = getTargetForTos(tos);

    double latencyTarget = target.latency;
    double pdrTarget = target.pdr;
    double loadTarget = target.load;

    //get pdr window (rat accumulated)
    double pdr = getPdr(ueId);
    //get load
    double towerLoad = getRatLoad(usedRat);

    //calc violations
    bool latencyViolation = latencySec > latencyTarget;
    bool pdrViolation = pdr < pdrTarget;
    bool loadViolation = towerLoad > loadTarget;

    int totalViolations = 0;
    if (latencyViolation) totalViolations++;
    if (pdrViolation) totalViolations++;
    if (loadViolation) totalViolations++;

    //write violations results to struct
    auto& stats = qosStats[tos];

    stats.totalPackets++;

    stats.latencyViolations += latencyViolation;
    stats.pdrViolations += pdrViolation;
    stats.loadViolations += loadViolation;

    stats.totalViolations += totalViolations;

    if (totalViolations > 0) {
        stats.violatedPackets++;
    }


    //record network condition
    // Aggregate network conditions by ToS and RAT
    if (usedRat == 0 || usedRat == 1) {

        auto& stats = netStats[tos][usedRat];

        stats.latencySum += latencySec;
        stats.pdrSum += ratPdr;
        stats.loadSum += towerLoad;

        stats.count++;
    }




}




double QoSManager::getPdr(MacNodeId ueId) const
{
    auto it = recentPdrWindow.find(ueId);

    if (it == recentPdrWindow.end() || it->second.empty())
        return 0.5;

    int received = 0;

    for (int x : it->second) {
        if (x == 1)
            received++;
    }

    return (double)received / it->second.size();
}

double QoSManager::getRatLoad(int rat) const
{
    if (recentRatPackets.empty())
        return 0.0;

    int count = 0;

    for (int r : recentRatPackets) {
        if (r == rat)
            count++;
    }

    return (double)count / recentRatPackets.size();
}

double QoSManager::getLatency(MacNodeId ueId, int usedRat) const
{
    auto ueIt = latencyByRat.find(ueId);
    if (ueIt == latencyByRat.end()) {

        return 0.0;
    }

    auto ratIt = ueIt->second.find(usedRat);
    if (ratIt == ueIt->second.end()) {

        return 0.0;
    }

    return ratIt->second;
}




QoSManager::QoSTarget QoSManager::getTargetForTos(int tos) const
{
    if (tos < 1 || tos > (int)tosTargets.size()) {
        throw inet::cRuntimeError("Invalid ToS %d", tos);
    }

    return tosTargets[tos - 1];
}


