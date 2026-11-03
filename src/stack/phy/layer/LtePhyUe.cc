//
//                  Simu5G
//
// Authors: Giovanni Nardini, Giovanni Stea, Antonio Virdis (University of Pisa)
//
// This file is part of a software released under the license included in file
// "license.pdf". Please read LICENSE and README files before using it.
// The above files and the present reference are part of the software itself,
// and cannot be removed from it.
//

#include <assert.h>
#include "stack/phy/layer/LtePhyUe.h"

#include "stack/ip2nic/IP2Nic.h"
#include "stack/phy/packet/LteFeedbackPkt.h"
#include "stack/phy/feedback/LteDlFeedbackGenerator.h"
#include <stack/phy/layer/calParameter.h>

#include <boost/functional/hash.hpp>

calParameter* calculateParameter = new calParameter();

bool isPerformedAnalysisDensityLtePhyUe = false, isSToredPerformedAnalysis_LtePhyUe = false, isPerformedAnalysisSpeedLtePhyUe = false;
int totalVehicles = 0;
double eachTowerLoad = 0.1, graphTL = 0.1;
//int prevRAT = 0, curRAT = 1, chgRATSimTime = 0;
int selected5G_LtePhyUe = 0, selected4G_LtePhyUe = 0, switchPinPongRAT = 0, switchedRAT = 0;
int count1, count2, count3, count4, count5, count6;

std::map<MacNodeId, std::set<MacNodeId>> globalVirtualEdgeMap;
std::map<std::pair<MacNodeId, MacNodeId>, double> distanceMap_LtePhyUe;
//sarsa
std::map<std::pair<MacNodeId, MacNodeId>, double> q_val_LtePhyUe;
std::vector<double> q_val_5G, q_val_4G;
std::map<MacNodeId, MacNodeId> q_max_srv_tower_map;
double norm_q_val, max_q_val;
std::vector<double> sizeVEN;
std::map<int, std::tuple<int, int, int>> predDirUEMap;
std::map<int, std::tuple<int, int>> towerLocUEMap;
double score5G = 0, score4G = 0;
std::vector<double> score5GV,score4GV;
std::map<int, std::vector<int>> graphRM;  // towerId -> connected nodeIds

double vSpeedLtePhyUe;
enum SpeedCategoryLtePhyUe {
    SPEED_020LtePhyUe,      // 0-20 km/h
    SPEED_2140LtePhyUe,     // 21-40 km/h
    SPEED_4160LtePhyUe,     // 41-60 km/h
    SPEED_6180LtePhyUe,     // 61-80 km/h
    SPEED_81100LtePhyUe,    // 81-100 km/h
    SPEED_101120LtePhyUe,   // 101-120 km/h
    SPEED_121140LtePhyUe,   // 121-140 km/h
    SPEED_141160LtePhyUe,   // 141-160 km/h
    SPEED_160PLUSLtePhyUe,  // 160+ km/h
    SPEED_COUNTLtePhyUe     // Number of speed categories
};
std::vector<double> vehicleSpeedsLtePhyUe;
// Network type counts for each speed category: [speed category][network type]
std::vector<std::vector<int>> networkCountsLtePhyUe; // networkCounts[i][0] for 5G, networkCounts[i][1] for 4G
std::vector<long long> speedCategoryCountsLtePhyUe(SPEED_COUNTLtePhyUe, 1); // Store counts for speed categories


Define_Module(LtePhyUe);

using namespace inet;

LtePhyUe::LtePhyUe()
{
    handoverStarter_ = nullptr;
    handoverTrigger_ = nullptr;
    cqiDlSum_ = cqiUlSum_ = 0;
    cqiDlCount_ = cqiUlCount_ = 0;
}

LtePhyUe::~LtePhyUe()
{
    cancelAndDelete(handoverStarter_);
    delete das_;
}

void LtePhyUe::initialize(int stage)
{
    LtePhyBase::initialize(stage);

    if (stage == inet::INITSTAGE_LOCAL)
    {
        isNr_ = false;        // this might be true only if this module is a NrPhyUe
        nodeType_ = UE;
        useBattery_ = false;  // disabled
        enableHandover_ = par("enableHandover");
        handoverLatency_ = par("handoverLatency").doubleValue();
        handoverDetachment_ = handoverLatency_/2.0;                      // TODO: make this configurable from NED
        handoverAttachment_ = handoverLatency_ - handoverDetachment_;
        dynamicCellAssociation_ = par("dynamicCellAssociation");
        if (par("minRssiDefault").boolValue())
            minRssi_ = binder_->phyPisaData.minSnr();
        else
            minRssi_ = par("minRssi").doubleValue();

        currentMasterRssi_ = -999.0;
        candidateMasterRssi_ = -999.0;
        hysteresisTh_ = 0;
        hysteresisFactor_ = 10;
        handoverDelta_ = 0.00001;

        dasRssiThreshold_ = 1.0e-5;
        das_ = new DasFilter(this, binder_, nullptr, dasRssiThreshold_);

        servingCell_ = registerSignal("servingCell");
        averageCqiDl_ = registerSignal("averageCqiDl");
        averageCqiUl_ = registerSignal("averageCqiUl");

        if (!hasListeners(averageCqiDl_))
            error("no phy listeners");

        WATCH(nodeType_);
        WATCH(masterId_);
        WATCH(candidateMasterId_);
        WATCH(dasRssiThreshold_);
        WATCH(currentMasterRssi_);
        WATCH(candidateMasterRssi_);
        WATCH(hysteresisTh_);
        WATCH(hysteresisFactor_);
        WATCH(handoverDelta_);
    }
    else if (stage == inet::INITSTAGE_PHYSICAL_ENVIRONMENT)
    {
        if (useBattery_)
        {
            // TODO register the device to the battery with two accounts, e.g. 0=tx and 1=rx
            // it only affects statistics
            //registerWithBattery("LtePhy", 2);
//            txAmount_ = par("batteryTxCurrentAmount");
//            rxAmount_ = par("batteryRxCurrentAmount");
//
//            WATCH(txAmount_);
//            WATCH(rxAmount_);
        }

        txPower_ = ueTxPower_;

        lastFeedback_ = 0;

        handoverStarter_ = new cMessage("handoverStarter");

        if (isNr_)
        {
            mac_ = check_and_cast<LteMacUe *>(
                getParentModule()-> // nic
                getSubmodule("nrMac"));
            rlcUm_ = check_and_cast<LteRlcUm*>(
                getParentModule()-> // nic
                getSubmodule("nrRlc")->
                    getSubmodule("um"));
        }
        else
        {
            mac_ = check_and_cast<LteMacUe *>(
                getParentModule()-> // nic
                getSubmodule("mac"));
            rlcUm_ = check_and_cast<LteRlcUm*>(
                getParentModule()-> // nic
                getSubmodule("rlc")->
                    getSubmodule("um"));
        }
        pdcp_ = check_and_cast<LtePdcpRrcBase*>(
            getParentModule()-> // nic
            getSubmodule("pdcpRrc"));

        // get local id
        if (isNr_)
        {
            nodeId_ = getAncestorPar("nrMacNodeId");
//            std::cout << nodeId_ << " - NR UE" << endl;
        }
        else
        {
            nodeId_ = getAncestorPar("macNodeId");
//            std::cout << nodeId_ << " - LTE UE" << endl;
        }
        EV << "Local MacNodeId: " << nodeId_ << endl;
    }
    else if (stage == inet::INITSTAGE_PHYSICAL_LAYER)
    {
        // get serving cell from configuration
        // TODO find a more elegant way
        if (isNr_)
        {
            masterId_ = getAncestorPar("nrMasterId");
//            std::cout << masterId_ << " - NR Tower" << endl;
        }
        else
        {
            masterId_ = getAncestorPar("masterId");
//            std::cout << masterId_ << " - LTE Tower" << endl;
        }
        candidateMasterId_ = masterId_;

        // find the best candidate master cell
        if (dynamicCellAssociation_)
        {
            // this is a fictitious frame that needs to compute the SINR
            LteAirFrame *frame = new LteAirFrame("cellSelectionFrame");
            UserControlInfo *cInfo = new UserControlInfo();

            // get the list of all eNodeBs in the network
            std::vector<EnbInfo*>* enbList = binder_->getEnbList();
            std::vector<EnbInfo*>::iterator it = enbList->begin();
            for (; it != enbList->end(); ++it)
            {
                // the NR phy layer only checks signal from gNBs
                if (isNr_ && (*it)->nodeType != GNODEB)
                    continue;

                // the LTE phy layer only checks signal from eNBs
                if (!isNr_ && (*it)->nodeType != ENODEB)
                    continue;

                MacNodeId cellId = (*it)->id;
                LtePhyBase* cellPhy = check_and_cast<LtePhyBase*>((*it)->eNodeB->getSubmodule("cellularNic")->getSubmodule("phy"));
                double cellTxPower = cellPhy->getTxPwr();
                Coord cellPos = cellPhy->getCoord();

                // check whether the BS supports the carrier frequency used by the UE
                double ueCarrierFrequency = primaryChannelModel_->getCarrierFrequency();
                LteChannelModel* cellChannelModel = cellPhy->getChannelModel(ueCarrierFrequency);
                if (cellChannelModel == nullptr)
                    continue;

                // build a control info
                cInfo->setSourceId(cellId);
                cInfo->setTxPower(cellTxPower);
                cInfo->setCoord(cellPos);
                cInfo->setFrameType(BROADCASTPKT);
                cInfo->setDirection(DL);

                // get RSSI from the BS
                std::vector<double>::iterator it;
                double rssi = 0;
                std::vector<double> rssiV = primaryChannelModel_->getRSRP(frame, cInfo);
                for (it = rssiV.begin(); it != rssiV.end(); ++it)
                    rssi += *it;
                rssi /= rssiV.size();   // compute the mean over all RBs

                EV << "LtePhyUe::initialize - RSSI from cell " << cellId << ": " << rssi << " dB (current candidate cell " << candidateMasterId_ << ": " << candidateMasterRssi_ << " dB)" << endl;

                if (rssi > candidateMasterRssi_)
                {
                    candidateMasterId_ = cellId;
                    candidateMasterRssi_ = rssi;
                }
            }
            delete cInfo;
            delete frame;

            // binder calls
            // if dynamicCellAssociation selected a different master
            if (candidateMasterId_ != 0 && candidateMasterId_ != masterId_)
            {
                binder_->unregisterNextHop(masterId_, nodeId_);
                binder_->registerNextHop(candidateMasterId_, nodeId_);
            }
            masterId_ = candidateMasterId_;
            // set serving cell
            if (isNr_)
                getAncestorPar("nrMasterId").setIntValue(masterId_);
            else
                getAncestorPar("masterId").setIntValue(masterId_);
            currentMasterRssi_ = candidateMasterRssi_;
            updateHysteresisTh(candidateMasterRssi_);
        }

        EV << "LtePhyUe::initialize - Attaching to eNodeB " << masterId_ << endl;

        das_->setMasterRuSet(masterId_);
        emit(servingCell_, (long)masterId_);
    }
    else if (stage == inet::INITSTAGE_NETWORK_CONFIGURATION)
    {
        // get cellInfo at this stage because the next hop of the node is registered in the IP2Nic module at the INITSTAGE_NETWORK_LAYER
        if (masterId_ > 0)
        {
            cellInfo_ = getCellInfo(nodeId_);
            int index = intuniform(0, binder_->phyPisaData.maxChannel() - 1);
            if (cellInfo_ != NULL)
            {
                cellInfo_->lambdaInit(nodeId_, index);
                cellInfo_->channelUpdate(nodeId_, intuniform(1, binder_->phyPisaData.maxChannel2()));
            }
        }
        else
            cellInfo_ = NULL;
    }
}

void LtePhyUe::handleSelfMessage(cMessage *msg)
{
    if (msg->isName("handoverStarter"))
        triggerHandover();
    else if (msg->isName("handoverTrigger"))
    {
        doHandover();
        delete msg;
        handoverTrigger_ = nullptr;
    }
}

//creating a combined UE id for all RAT
MacNodeId LtePhyUe::combinedNodeIdFun_LtePhyUe(MacNodeId nodeid)
{
    MacNodeId combinedNodeId;
    if(nodeid>=2049)
            combinedNodeId = 10000+nodeid;
    else if(nodeid>=1025 && nodeid<2049)
            combinedNodeId = 10000+nodeid+1024;
//    std::cout << "combinedNodeId_LtePhyUe: " << combinedNodeId_LtePhyUe << endl;

    return combinedNodeId;
}

//clear file data
void LtePhyUe::clearTxtFile(std::string filename)
{
    std::fstream file(filename, std::ios::out | std::ios::trunc);
}

//capturing distance between tower and node from LteRealisticChannelModel using file
void LtePhyUe::readFileNodeTowerDistance(const std::string& filename)
{
    std::ifstream inFile(filename);
    if (!inFile) {
//        std::cerr << "Error: Unable to open file for reading!" << endl;
        return;
    }
    // Use a key as a pair of (Node ID, Tower ID)
//        std::map<std::pair<int, int>, double> distanceMap_LtePhyUe;
        distanceMap_LtePhyUe.clear(); // Clear previous data

        int nodeId_chnlMdl, towerId_chnlMdl;
        double sqrDistance;

        // Read file line by line
        while (inFile >> nodeId_chnlMdl >> towerId_chnlMdl >> sqrDistance) {
            distanceMap_LtePhyUe[{nodeId_chnlMdl, towerId_chnlMdl}] = sqrDistance;
        }

        inFile.close(); // Close the file

        // Print the map contents
//        std::cout << "distanceMap_LtePhyUe Size: " << distanceMap_LtePhyUe.size() << endl;
//        for (const auto& entry : distanceMap_LtePhyUe) {
//            std::cout << "Node ID: " << entry.first.first
//                      << ", Tower ID: " << entry.first.second
//                      << ", Square Distance: " << entry.second << endl;
//        }
}

//finding min distance among distances for each ue and tower pairs
double LtePhyUe::findMinDistance(MacNodeId combinedNodeId_LtePhyUe)
{
    double minDistance = std::numeric_limits<double>::max();
    MacNodeId minTower = -1;

    // Iterate over the map to find the minimum distance for combinedNodeId_LtePhyUe
    for (const auto& [key, value] : distanceMap_LtePhyUe) {
        if (key.first == combinedNodeId_LtePhyUe && value < minDistance) {
            minDistance = value;
            minTower = key.second;
        }
    }

    if (minDistance == std::numeric_limits<double>::max())
    {
//        std::cout << "No entry found for Vehicle ID " << combinedNodeId_LtePhyUe << endl;
    }
    else
    {
//        std::cout << "Minimum distance for Vehicle ID " << combinedNodeId_LtePhyUe
//                  << " is: " << minDistance << " (Tower " << minTower << ")" << endl;
    }
    return minDistance;
}

//normalize q-value to make sure all RAT's tower provide same range QoE for their paramater
double LtePhyUe::normalizeZScore(const std::vector<double>& values, double new_q_val)
{
    if (values.empty()) return 0.0;  // Return 0 if no previous values exist

    double sum = 0.0, mean, stdDev = 0.0;

    // Step 1: Compute Mean
    for (double val : values) sum += val;
    mean = sum / values.size();

    // Step 2: Compute Standard Deviation
    for (double val : values) stdDev += (val - mean) * (val - mean);
    stdDev = std::sqrt(stdDev / values.size());

    // Step 3: Apply Z-score normalization to the new value
    return (stdDev > 0) ? (new_q_val - mean) / stdDev : 0.0;  // Avoid division by zero
}

//calculating max q-value among normalized q-values and corresponding tower that provide max q-value
std::pair<double, MacNodeId> LtePhyUe::getMaxNormQVal(MacNodeId combinedNodeId_LtePhyUe)
{
    MacNodeId bestTower = 0; // Default or invalid value
    double maxQVal = std::numeric_limits<double>::lowest();

    for (const auto& entry : q_val_LtePhyUe) {
        if (entry.first.first == combinedNodeId_LtePhyUe && entry.second > maxQVal) {
            maxQVal = entry.second;
            bestTower = entry.first.second;
        }
    }

    // If no valid entry was found, return NaN for the value and an invalid tower ID
    if (maxQVal == std::numeric_limits<double>::lowest()) {
        return {std::numeric_limits<double>::quiet_NaN(), MacNodeId()};
    }

    return {maxQVal, bestTower};
}

//get UE speed from file
double LtePhyUe::getNodeSpeed()
{
    double speedDouble = 0.0, avgSpeed_kmh = 0.0;

    std::ifstream file(filePath_ltePhyUe + "speedFile.txt");

    if (!file.is_open())
    {
        std::cerr << "Error: Unable to open speed file.\n";
        return 0.0;
    }

    std::string parData;
    while (std::getline(file, parData))
    {
        speedDouble = std::stod(parData); // Convert string to double
    }
    // Convert m/s to km/h
    avgSpeed_kmh = speedDouble * 3.6;

    file.close();
    return avgSpeed_kmh;
}

void LtePhyUe::getDirUEFromFile(const std::string& filePath)
{
    std::ifstream file(filePath);
    std::string line;

    // Skip header if present
    std::getline(file, line);

    // Read each line in the file
    while (std::getline(file, line)) {
        std::stringstream ss(line);
        std::string token;

        int ueId;
        int locationTime, coordX, coordY;

        // Extract UE_ID
        std::getline(ss, token, ',');
        ueId = std::stoi(token);

        // Extract Location_Time
        std::getline(ss, token, ',');
        locationTime = std::stoi(token);

        // Extract CoordX
        std::getline(ss, token, ',');
        coordX = std::stoi(token);

        // Extract CoordY
        std::getline(ss, token, ',');
        coordY = std::stoi(token);

        // Store in map with UE_ID as key (unique)
        predDirUEMap[ueId] = std::make_tuple(locationTime, coordX, coordY);
    }

    file.close();
}

double LtePhyUe::calculateDistance(const std::tuple<int, int>& towerCoord, const std::tuple<int, int>& nodeCoord)
{
    int dx = std::get<0>(towerCoord) - std::get<0>(nodeCoord);
    int dy = std::get<1>(towerCoord) - std::get<1>(nodeCoord);
    return std::sqrt(dx * dx + dy * dy);
}

void LtePhyUe::updateAlphaGamma(double avgUESpeed)
{
    if(avgUESpeed > 0 && avgUESpeed <= 60){
        q_alpha = 0.8;
        q_gamma = 0.8;
//        std::cout << "Low Speed" << endl;
    }
    else if(avgUESpeed > 61 && avgUESpeed <= 120){
        q_alpha = 0.5;
        q_gamma = 0.5;
//        std::cout << "Medium Speed" << endl;
    }
    else if(avgUESpeed > 121 && avgUESpeed <= 180){
        q_alpha = 0.3;
        q_gamma = 0.1;
//        std::cout << "High Speed" << endl;
    }
    else{
        q_alpha = 0.3;
        q_gamma = 0.1;
    }
}

// Function to calculate the degree of a specific tower
int LtePhyUe::getTowerDegree(int towerId) {
    return graphRM[towerId].size();  // returns 0 if not found
}

// Function to calculate the normalized tower load ratio
double LtePhyUe::getTowerLoadRatio(int towerId) {
    int currentDegree = getTowerDegree(towerId);

    int totalDegree = 0;
    for (const auto& [tower, neighbors] : graphRM) {
        totalDegree += neighbors.size();
    }

    return (totalDegree > 0) ? static_cast<double>(currentDegree) / totalDegree : 0.0;
}

void LtePhyUe::writeTowerNodeConnFile(const std::string& filename, MacNodeId towerId, MacNodeId nodeId)
{
    // Check if file is empty (not using std::filesystem)
    bool isEmpty = false;
    {
        std::ifstream inFile(filename);
        isEmpty = inFile.peek() == std::ifstream::traits_type::eof(); // true if file is empty
    }

    std::ofstream outFile(filename, std::ios::app); // Append mode
    if (outFile.is_open()) {
        // Write header only if file is empty
        if (isEmpty) {
            outFile << "towerId,nodeId\n";
        }

        outFile << towerId << "," << nodeId << "\n";
        outFile.close();
    } else {
        std::cerr << "Error: Could not open file " << filename << " for writing.\n";
    }
}

double LtePhyUe::isDifferenceLessThan15Percent(double value1, double value2) {
    // Handle division by zero cases
    if (value1 == 0 && value2 == 0) {
        return 0; // Both values are zero, so they are considered equal (0% difference)
    }

    // Calculate the absolute difference
    double difference = std::abs(value1 - value2);

    // Calculate the average of the two values
    double average = (value1 + value2) / 2.0;

    // Calculate the relative difference as a percentage of the average
    double relativeDifference = (difference / average);

    // Debugging output
//    std::cout << "relativeDifference: " << relativeDifference << endl;

    // Return 0 if the difference is less than 15%, otherwise return 1
    return (relativeDifference < 0.15) ? 0 : 1;
}

void LtePhyUe::handoverHandler(LteAirFrame* frame, UserControlInfo* lteInfo)
{
//    std::cout << "##### LtePhyUe: " << simTime() << " #####" << endl;

    MacNodeId curTower = lteInfo->getSourceId();
    MacNodeId curNode = nodeId_;
    //same node id for all UE, 5G or 4G
    combinedNodeId_LtePhyUe = combinedNodeIdFun_LtePhyUe(nodeId_);

    lteInfo->setDestId(nodeId_);
    if (!enableHandover_)
    {
        // Even if handover is not enabled, this call is necessary
        // to allow Reporting Set computation.
        if (getNodeTypeById(lteInfo->getSourceId()) == ENODEB && lteInfo->getSourceId() == masterId_)
        {
            // Broadcast message from my master enb
            das_->receiveBroadcast(frame, lteInfo);
        }

        delete frame;
        delete lteInfo;
        return;
    }

    frame->setControlInfo(lteInfo);
    double rssi;

    if (getNodeTypeById(lteInfo->getSourceId()) == ENODEB && lteInfo->getSourceId() == masterId_)
    {
        // Broadcast message from my master enb
        rssi = das_->receiveBroadcast(frame, lteInfo);
    }
    else
    {
        // Broadcast message from not-master enb
        std::vector<double>::iterator it;
        rssi = 0;
        std::vector<double> rssiV = primaryChannelModel_->getSINR(frame, lteInfo);
        for (it = rssiV.begin(); it != rssiV.end(); ++it)
            rssi += *it;
        rssi /= rssiV.size();
    }

    std::cout << "-----> Simtime: " << simTime() << " <-----" << endl;
    //20... series for 5G tower, 10... series series for 4G tower
    std::cout << "UE ID: " << nodeId_ << ", Combined UE ID: " << combinedNodeId_LtePhyUe << ", Tower ID: " << lteInfo->getSourceId() << endl;

    //calculating parameters
    //parameter-rssi
    rssi_cur = rssi;
    rssi_hys = (rssi_cur/rssi_past)+rssi_beta;
//    std::cout << "RSSI: " << rssi_cur << ", Past RSSI: " << rssi_past
//            << ", RSSI Beta: " << rssi_beta << ", RSSI Hysteresis: " << rssi_hys << endl;

    //parameter-sinr
    std::vector<double> sinrV = primaryChannelModel_->getSINR_bgUe(frame, lteInfo);
    sinr_cur = *std::max_element(sinrV.begin(), sinrV.end());
    sinr_hys = (sinr_cur/sinr_past)+sinr_beta;
//    std::cout << "SINR: " << sinr_cur << ", Past SINR: " << sinr_past
//            << ", SINR Beta: " << sinr_beta << ", SINR Hysteresis: " << sinr_hys << endl;

    //parameter-rsrp
    std::vector<double> rsrpV = primaryChannelModel_->getRSRP(frame, lteInfo);
    rsrp_cur = *std::max_element(rsrpV.begin(), rsrpV.end());
    rsrp_hys = (rsrp_cur/rsrp_past)+rsrp_beta;
//    std::cout << "RSRP: " << rsrp_cur << ", Past RSRP: " << rsrp_past
//            << ", RSRP Beta: " << rsrp_beta << ", RSRP Hysteresis: " << rsrp_hys << endl;

    double numBand = primaryChannelModel_->getNumBands();
//    std::cout << "Number of Resource Band: " << numBand << endl;

    //parameter-rsrq
    rsrq_cur = (numBand * rsrp_cur) / rssi_cur;
//    std::cout << "RSRQ: " << rsrq_cur << endl;

    //parameter-towerload
    eachTowerLoad = calculateParameter->calculateEachTowerLoad(lteInfo, frame);
    graphRM[curTower].push_back(combinedNodeId_LtePhyUe);
    for (const auto& [tower, nodes] : graphRM)
    {
//        std::cout << "Graph: Tower " << tower << " connected to nodes: ";
//        for (int node : nodes) std::cout << node << " ";
//        std::cout << endl;
    }
    //clear 50% of graph data
    if ((int)simTime().dbl() % 5 == 0)
    {
        int count = 0;
        int halfSize = graphRM.size() / 2;
        for (auto it = graphRM.begin(); it != graphRM.end() && count < halfSize; )
        {
            it = graphRM.erase(it);
            count++;
        }
    }

//    graphTL = calculateParameter->graphRM(curTower, curNode);
    towerload_cur = getTowerLoadRatio(curTower);
    if (towerload_cur >= 0)
        towerload_hys = (towerload_cur/towerload_past)+towerload_beta;

//    std::cout << "Tower Load: " << towerload_cur << ", Past Tower Load: " << towerload_past
//            << ", Tower Load Beta: " << towerload_beta << ", Tower Load Hysteresis: " << towerload_hys << endl;

    //parameter-distance
    readFileNodeTowerDistance(filePath_ltePhyUe + "distance.txt");
    auto it = distanceMap_LtePhyUe.find(std::make_pair(combinedNodeId_LtePhyUe, curTower));
    if (it != distanceMap_LtePhyUe.end())
    {
        dist_cur = it->second;
//        std::cout << "Distance for (" << combinedNodeId_LtePhyUe << ", " << curTower << ") is: " << dist_cur << endl;
    }
    dist_min = findMinDistance(combinedNodeId_LtePhyUe);
    dist_hys = (dist_min/dist_cur)+dist_beta;
//    std::cout << "Distance: " << dist_cur << ", Past Distance: " << dist_past << ", Min Distance: " << dist_min
//              << ", Beta Distance: " << dist_beta << ", Distance Hysteresis: " << dist_hys << endl;

    //calculating speed
    UESpeed = getNodeSpeed();
//    std::cout << "Node Speed: " << UESpeed << endl;

    //setting alpha, gamma
    UESpeedV.push_back(UESpeed);
    if ((int)simTime().dbl() % 5 == 0)
    {
        double avgUESpeed = std::accumulate(UESpeedV.begin(), UESpeedV.end(), 0.0) / UESpeedV.size();
        updateAlphaGamma(avgUESpeed);
        UESpeedV.clear();
    }

    //parameter-direction prediction
    if((int)simTime().dbl() % 10 == 0)
    {
        getDirUEFromFile(filePath_ltePhyUe + "predicted_coordinates.csv");
        auto it = predDirUEMap.find(combinedNodeId_LtePhyUe);
        if (it != predDirUEMap.end())
        {
            // If the key exists, extract and print the values
            std::tie(locationTime, predCoordX, predCoordY) = it->second;

            // Print the data for the given combinedNodeId_LtePhyUe
//            std::cout << "UE: " << combinedNodeId_LtePhyUe << ":" << endl;
//            std::cout << "\tLocationTime: " << locationTime
//                      << ", CoordX: " << predCoordX
//                      << ", CoordY: " << predCoordY << endl;
        }
        int towerCoordX = (int)lteInfo->getCoord().x;
        int towerCoordY = (int)lteInfo->getCoord().y;
        towerLocUEMap[curTower] = std::make_tuple(towerCoordX, towerCoordY);

        auto nodeCoord = std::make_tuple(std::get<1>(predDirUEMap[combinedNodeId_LtePhyUe]), std::get<2>(predDirUEMap[combinedNodeId_LtePhyUe])); // Get the node's coordinates

        // Variables to track the minimum distance and corresponding tower
        minDistance = std::numeric_limits<double>::max();

        // Iterate over all towers in towerLocUEMap
        for (const auto& tower : towerLocUEMap)
        {
            double dist = calculateDistance(tower.second, nodeCoord); // Calculate distance for each tower
            if (dist < minDistance) {
                minDistance = dist; // Update minimum distance
                predClosestTower = tower.first; // Update closest tower
            }
        }
//        std::cout << "The closest tower to combinedNodeId_LtePhyUe " << combinedNodeId_LtePhyUe
//                << " is tower " << predClosestTower << " with a minimum distance of " << minDistance << endl;
    }

    //parameter-throughput

    //function for calculating avg beta
    auto compute_average = [](const std::vector<double>& vec) -> double {
            return vec.empty() ? 0.0 : std::accumulate(vec.begin(), vec.end(), 0.0) / vec.size();
    };

    if((int)simTime().dbl() % 5 == 0)
    {
        //size of VEN
        double numTowersVEN = globalVirtualEdgeMap.size();
        sizeVEN.push_back(numTowersVEN);
        globalVirtualEdgeMap.clear();
        q_val_5G.clear();
        q_val_4G.clear();
    }

    //VEN Formation -> includes towers to VEN, if matches hys conditions
    //Considering different hys for each RAT, e.g. 5G's hys and 4G's are different as they have different range for QoE
    if ((rssi_cur >= (rssi_past-rssi_hys)) && (sinr_cur >= (sinr_past-sinr_hys)) && (rsrp_cur >= (rsrp_past-rsrp_hys)) &&
            (dist_cur <= (dist_past+dist_hys)) && (towerload_cur <= (towerload_past+towerload_hys)))
    {
        globalVirtualEdgeMap[combinedNodeId_LtePhyUe].insert(curTower);
    }
    globalVirtualEdgeMap[combinedNodeId_LtePhyUe].insert(predClosestTower);
    //storing past values
    rssi_past = rssi_cur, sinr_past = sinr_cur, rsrp_past = rsrp_cur, towerload_past = towerload_cur, dist_past = dist_cur;

/*    for (const auto& pair : globalVirtualEdgeMap)
    {
        std::cout << "[VEN] -> Vehicle: " << pair.first << ", List of Tower(s): ";
        for (int val : pair.second)
        {
            std::cout << val << " ";
        }
        std::cout << endl;
    }*/

    // =========================================================
    // OLD TS LOGIC (Actor-Critic SARSA) - REPLACEMENT
    // =========================================================

    // Decide at a controlled interval (handoverHandler runs per received frame)

    const int DECISION_PERIOD_SEC = 1;  // adjust (1, 5, 10...) to reduce jitter

    int nowT = (int)simTime().dbl();
    if (nowT - lastDecisionTime >= DECISION_PERIOD_SEC) {
        lastDecisionTime = nowT;

        // Old RL decision: 0 => 5G, 1 => 4G, -1 => tie
        AcSarsaRL::RLDecision tsResult =
            acSarsaRl_.actorCriticSARSA(
                combinedNodeId_LtePhyUe
            );

        int choice = tsResult.networkType;
        double reward = tsResult.reward;



        // Tie/fallback: keep previous RAT (or choose based on tower id)
        if (choice == -1)
            choice = prevRAT;

        // Apply decision
        if (choice == 0) {
            curRAT = 0;
            tsDecision = 0;
            selected5G_LtePhyUe++;
            determineSpeedCatMetLtePhyUe(0);
        } else {
            curRAT = 1;
            tsDecision = 1;
            selected4G_LtePhyUe++;
            determineSpeedCatMetLtePhyUe(1);
        }

        // Optional: write decision
        calculateParameter->writeIntValueFile(
            filePath_ltePhyUe + "tsDecision.txt",
            tsDecision
        );

        calculateParameter->writeDoubleValueFile(
            filePath_ltePhyUe + "tsReward.txt",
            reward
        );

        // Switching stats (keeps your existing behaviour)
        std::cout << "curRAT: " << curRAT << ", prevRAT: " << prevRAT << std::endl;

        if (curRAT != prevRAT) {
            switchedRAT++;

            if (nowT - chgRATSimTime <= 2) {
                switchPinPongRAT++;
                determineSpeedCatMetLtePhyUe(2);
                std::cout << "switchRAT: " << switchPinPongRAT << std::endl;
            }

            prevRAT = curRAT;
            chgRATSimTime = nowT;
        }
    }



    if (lteInfo->getSourceId() != masterId_ && rssi < minRssi_)
    {
        EV << "Signal too weak from a candidate master - minRssi[" << minRssi_ << "]" << endl;
        delete frame;
        return;
    }


    if (rssi > candidateMasterRssi_ + hysteresisTh_)
    {
        if (lteInfo->getSourceId() == masterId_)
        {
            // receiving even stronger broadcast from current master
            currentMasterRssi_ = rssi;
            candidateMasterId_ = masterId_;
            candidateMasterRssi_ = rssi;
            hysteresisTh_ = updateHysteresisTh(currentMasterRssi_);
            cancelEvent(handoverStarter_);
        }
        else
        {
            // broadcast from another master with higher rssi
            candidateMasterId_ = lteInfo->getSourceId();
            candidateMasterRssi_ = rssi;
            hysteresisTh_ = updateHysteresisTh(rssi);
            binder_->addHandoverTriggered(nodeId_, masterId_, candidateMasterId_);

            // schedule self message to evaluate handover parameters after
            // all broadcast messages are arrived
            if (!handoverStarter_->isScheduled())
            {
                // all broadcast messages are scheduled at the very same time, a small delta
                // guarantees the ones belonging to the same turn have been received
                scheduleAt(simTime() + handoverDelta_, handoverStarter_);
            }
        }
    }
    else
    {
        if (lteInfo->getSourceId() == masterId_)
        {
            if (rssi >= minRssi_)
            {
                currentMasterRssi_ = rssi;
                candidateMasterRssi_ = rssi;
                hysteresisTh_ = updateHysteresisTh(rssi);
            }
            else  // lost connection from current master
            {
                if (candidateMasterId_ == masterId_)  // trigger detachment
                {
                    candidateMasterId_ = 0;
                    candidateMasterRssi_ = 0;
                    hysteresisTh_ = updateHysteresisTh(0);
                    binder_->addHandoverTriggered(nodeId_, masterId_, candidateMasterId_);

                    if (!handoverStarter_->isScheduled())
                    {
                        // all broadcast messages are scheduled at the very same time, a small delta
                        // guarantees the ones belonging to the same turn have been received
                        scheduleAt(simTime() + handoverDelta_, handoverStarter_);
                    }
                }
                // else do nothing, a stronger RSSI from another nodeB has been found already
            }
        }
    }

    //calling performance analysis
    performanceAnalysisDensityLtePhyUe();
    //calling performance analysis
    performanceAnalysisSpeedLtePhyUe();
    //storing performance analysis to file
    storePerformanceAnalysisLtePhyUe();

    delete frame;
}

//storing CMD output to file
void LtePhyUe::storePerformanceAnalysisLtePhyUe()
{
    if (simTime().dbl() > 100 && !isSToredPerformedAnalysis_LtePhyUe)
    {
        isSToredPerformedAnalysis_LtePhyUe = true;

        int result;
        time_t t = time(0);
        struct tm *now = localtime(&t);

        char buffer[80];
        strftime(buffer, 80, "%Y%m%d%H%M%S", now);
        char oldname[] = "/home/mmayon/Research/OMNETPP/omnetpp60/Results_CMD/outputCMD.txt";
        std::string str(buffer);
        std::string strNewFile = "/home/mmayon/Research/OMNETPP/omnetpp60/Results_CMD/" + str + ".txt";
        int len = strNewFile.length();
        char buffer_new[len + 1];
        strcpy(buffer_new, strNewFile.c_str());
        result = rename(oldname, buffer_new);
    }
}

///performance analysis
void LtePhyUe::performanceAnalysisDensityLtePhyUe()
{
    if (simTime().dbl() > 100 && !isPerformedAnalysisDensityLtePhyUe) {
        isPerformedAnalysisDensityLtePhyUe = true; // To print one time

        int totalSelections = selected5G_LtePhyUe + selected4G_LtePhyUe;
        double percentage5G = (static_cast<double>(selected5G_LtePhyUe) / totalSelections) * 100;
        double percentage4G = (static_cast<double>(selected4G_LtePhyUe) / totalSelections) * 100;

        // Calculate the average VEN size
        double totalTowers = 6;
        double avgSize = sizeVEN.empty() ? 0.0 : static_cast<double>(std::accumulate(sizeVEN.begin(), sizeVEN.end(), 0)) / sizeVEN.size();
        double ratioAvgSize = avgSize / totalTowers;

        double ratioSwitchPinPongRAT = switchedRAT / switchPinPongRAT;

        // Output the results once
        std::cout << "---------------------------------------------------------------" << endl;
        std::cout << "End Simtime (LtePhyUe) - Density - " << simTime().dbl() << endl;
        std::cout << "Number of Selected 5G RAT: " << selected5G_LtePhyUe << endl;
        std::cout << "Number of Selected 4G RAT: " << selected4G_LtePhyUe << endl;
        std::cout << "Percentage of Selected 5G RAT: " << percentage5G << "%" << endl;
        std::cout << "Percentage of Selected 4G RAT: " << percentage4G << "%" << endl;
        std::cout << "Ping-pong/Immediate Switching Between RATs: " << switchPinPongRAT << endl;
        std::cout << "Ratio of Ping-pong/Immediate Switching Between RATs: " << ratioSwitchPinPongRAT << endl;
        std::cout << "Avg VEN Size: " << avgSize << endl;
        std::cout << "Ratio of Avg VEN Size: " << ratioAvgSize << endl;
        std::cout << "---------------------------------------------------------------" << endl;
    }
}

void LtePhyUe::performanceAnalysisSpeedLtePhyUe()
{
    if (simTime().dbl() > 100 && !isPerformedAnalysisSpeedLtePhyUe) {
        isPerformedAnalysisSpeedLtePhyUe = true; // To print one time
        // Output the results once
        std::cout << "---------------------------------------------------------------" << endl;
        std::cout << "End Simtime (LtePhyUe) - Speed - " << simTime().dbl() << endl;

        // Calculate total speed category counts
        long long totalCounts = 0;
        for (int i = 0; i < SPEED_COUNTLtePhyUe; i++) {
            totalCounts += speedCategoryCountsLtePhyUe[i];
        }
        double speedVal = 0;
        // Output speed category counts and percentages
        for (int i = 0; i < SPEED_COUNTLtePhyUe; i++) {
            speedVal=20+(i*20);
            std::cout << "Speed Category " << speedVal << " Count: " << speedCategoryCountsLtePhyUe[i] << endl;
            std::cout << "Speed Category " << speedVal << " Ratio of of Selected 5G RAT: " << networkCountsLtePhyUe[i][0] << endl;
            std::cout << "Speed Category " << speedVal << " Ratio of Selected 4G RAT: " << networkCountsLtePhyUe[i][1] << endl;

            // Calculate and output percentages for 5G and 4G
            if (totalCounts > 0) { // Prevent division by zero
                double percentage5G = (static_cast<double>(networkCountsLtePhyUe[i][0]) / totalCounts) * 100;
                double percentage4G = (static_cast<double>(networkCountsLtePhyUe[i][1]) / totalCounts) * 100;

                std::cout << "Speed Category " << speedVal << " Percentage of Ratio of Selected 5G RAT:: " << percentage5G << endl;
                std::cout << "Speed Category " << speedVal << " Percentage of Ratio  of Selected 4G RAT: " << percentage4G << endl;
            }
            std::cout << "Speed Category " << speedVal << " Ratio of Ping-pong/Immediate Switching Between RATs: " << networkCountsLtePhyUe[i][2] << endl;
            std::cout << "Speed Category " << speedVal << " Ratio of Avg VEN Size: " << networkCountsLtePhyUe[i][3] << endl;
        }
        std::cout << "---------------------------------------------------------------" << endl;
    }
}

void LtePhyUe::determineSpeedCatMetLtePhyUe(int metricType)
{
    // Initialize the networkCounts 2D vector
    networkCountsLtePhyUe.resize(SPEED_COUNTLtePhyUe, std::vector<int>(2, 0)); // 0 for 5G, 1 for 4G

    double speedDouble = getNodeSpeed();

    vSpeedLtePhyUe = speedDouble * 3.6; // converting to km/h
    vehicleSpeedsLtePhyUe.push_back(vSpeedLtePhyUe);

    // Categorize speed
    SpeedCategoryLtePhyUe category = categorizeSpeedLtePhyUe(vSpeedLtePhyUe);
    speedCategoryCountsLtePhyUe[category]++; // Increment the count for this speed category

    // Determine network type and update counts
    int networkType = metricType; // Assume this function returns the current network type (0 for 5G, 1 for 4G)

    if (networkType == 0) {
        networkCountsLtePhyUe[category][0]++; // Increment 5G count for the current speed category
    }
    else if (networkType == 1) {
        networkCountsLtePhyUe[category][1]++; // Increment 4G count for the current speed category
    }
    else if (networkType == 2) {
        networkCountsLtePhyUe[category][2]++; // Increment Ping-pong RAT count for the current speed category
    }
    else if (networkType == 2) {
        networkCountsLtePhyUe[category][3]++; // Increment VEN Size count for the current speed category
    }
}

// Categorize a vehicle's speed
LtePhyUe::SpeedCategoryLtePhyUe LtePhyUe::categorizeSpeedLtePhyUe(double vSpeedLtePhyUe)
{
    if (vSpeedLtePhyUe <= 20) {
        return SPEED_020LtePhyUe;
    } else if (vSpeedLtePhyUe <= 40) {
        return SPEED_2140LtePhyUe;
    } else if (vSpeedLtePhyUe <= 60) {
        return SPEED_4160LtePhyUe;
    } else if (vSpeedLtePhyUe <= 80) {
        return SPEED_6180LtePhyUe;
    } else if (vSpeedLtePhyUe <= 100) {
        return SPEED_81100LtePhyUe;
    } else if (vSpeedLtePhyUe <= 120) {
        return SPEED_101120LtePhyUe;
    } else if (vSpeedLtePhyUe <= 140) {
        return SPEED_121140LtePhyUe;
    } else if (vSpeedLtePhyUe <= 160) {
        return SPEED_141160LtePhyUe;
    } else {
        return SPEED_160PLUSLtePhyUe;
    }
}

void LtePhyUe::triggerHandover()
{
    ASSERT(masterId_ != candidateMasterId_);

    if (candidateMasterRssi_ == 0)
        EV << NOW << " LtePhyUe::triggerHandover - UE " << nodeId_ << " lost its connection to eNB " << masterId_ << ". Now detaching... " << endl;
    else if (masterId_ == 0)
        EV << NOW << " LtePhyUe::triggerHandover - UE " << nodeId_ << " is starting attachment procedure to eNB " << candidateMasterId_ << "... " << endl;
    else
        EV << NOW << " LtePhyUe::triggerHandover - UE " << nodeId_ << " is starting handover to eNB " << candidateMasterId_ << "... " << endl;

    binder_->addUeHandoverTriggered(nodeId_);

    // inform the UE's IP2Nic module to start holding downstream packets
    IP2Nic* ip2nic =  check_and_cast<IP2Nic*>(getParentModule()->getSubmodule("ip2nic"));
    ip2nic->triggerHandoverUe(candidateMasterId_);
    binder_->removeHandoverTriggered(nodeId_);

    // inform the eNB's IP2Nic module to forward data to the target eNB
    if (masterId_ != 0 && candidateMasterId_ != 0)
    {
        IP2Nic* enbIp2Nic =  check_and_cast<IP2Nic*>(getSimulation()->getModule(binder_->getOmnetId(masterId_))->getSubmodule("cellularNic")->getSubmodule("ip2nic"));
        enbIp2Nic->triggerHandoverSource(nodeId_,candidateMasterId_);
    }

    double handoverLatency;
    if (masterId_ == 0)                        // attachment only
        handoverLatency = handoverAttachment_;
    else if (candidateMasterId_ == 0)          // detachment only
        handoverLatency = handoverDetachment_;
    else
        handoverLatency = handoverDetachment_ + handoverAttachment_;

    handoverTrigger_ = new cMessage("handoverTrigger");
    scheduleAt(simTime() + handoverLatency, handoverTrigger_);
}

void LtePhyUe::doHandover()
{
    // if masterId_ == 0, it means the UE was not attached to any eNodeB, so it only has to perform attachment procedures
    // if candidateMasterId_ == 0, it means the UE is detaching from its eNodeB, so it only has to perform detachment procedures

    if (masterId_ != 0)
    {
        // Delete Old Buffers
        deleteOldBuffers(masterId_);

        // amc calls
        LteAmc *oldAmc = getAmcModule(masterId_);
        oldAmc->detachUser(nodeId_, UL);
        oldAmc->detachUser(nodeId_, DL);
    }

    if (candidateMasterId_ != 0)
    {
        LteAmc *newAmc = getAmcModule(candidateMasterId_);
        assert(newAmc != nullptr);
        newAmc->attachUser(nodeId_, UL);
        newAmc->attachUser(nodeId_, DL);
    }

    // binder calls
    if (masterId_ != 0)
        binder_->unregisterNextHop(masterId_, nodeId_);

    if (candidateMasterId_ != 0)
    {
        binder_->registerNextHop(candidateMasterId_, nodeId_);
        das_->setMasterRuSet(candidateMasterId_);
    }
    binder_->updateUeInfoCellId(nodeId_,candidateMasterId_);

    // @author Alessandro Noferi
    if(getParentModule()->getParentModule()->findSubmodule("ueCollector") != -1)
    {
        binder_->moveUeCollector(nodeId_, masterId_, candidateMasterId_);
    }

    // change masterId and notify handover to the MAC layer
    MacNodeId oldMaster = masterId_;
    masterId_ = candidateMasterId_;
    mac_->doHandover(candidateMasterId_);  // do MAC operations for handover
    currentMasterRssi_ = candidateMasterRssi_;
    hysteresisTh_ = updateHysteresisTh(currentMasterRssi_);

    // update cellInfo
    if (masterId_ != 0)
        cellInfo_->detachUser(nodeId_);

    if (candidateMasterId_ != 0)
    {
        CellInfo* oldCellInfo = cellInfo_;
        LteMacEnb* newMacEnb =  check_and_cast<LteMacEnb*>(getSimulation()->getModule(binder_->getOmnetId(candidateMasterId_))->getSubmodule("cellularNic")->getSubmodule("mac"));
        CellInfo* newCellInfo = newMacEnb->getCellInfo();
        newCellInfo->attachUser(nodeId_);
        cellInfo_ = newCellInfo;
        if (oldCellInfo == NULL)
        {
            // first time the UE is attached to someone
            int index = intuniform(0, binder_->phyPisaData.maxChannel() - 1);
            cellInfo_->lambdaInit(nodeId_, index);
            cellInfo_->channelUpdate(nodeId_, intuniform(1, binder_->phyPisaData.maxChannel2()));
        }
    }

    // update DL feedback generator
    LteDlFeedbackGenerator* fbGen;
    fbGen = check_and_cast<LteDlFeedbackGenerator*>(getParentModule()->getSubmodule("dlFbGen"));
    fbGen->handleHandover(masterId_);

    // collect stat
    emit(servingCell_, (long)masterId_);

    if (masterId_ == 0)
    {
        EV << NOW << " LtePhyUe::doHandover - UE " << nodeId_ << " detached from the network" << endl;
    }
    else
    {
        EV << NOW << " LtePhyUe::doHandover - UE " << nodeId_ << " has completed handover to eNB " << masterId_ << "... " << endl;
    }

    binder_->removeUeHandoverTriggered(nodeId_);

    // inform the UE's IP2Nic module to forward held packets
    IP2Nic* ip2nic =  check_and_cast<IP2Nic*>(getParentModule()->getSubmodule("ip2nic"));
    ip2nic->signalHandoverCompleteUe();

    // inform the eNB's IP2Nic module to forward data to the target eNB
    if (oldMaster != 0 && candidateMasterId_ != 0)
    {
        IP2Nic* enbIp2Nic =  check_and_cast<IP2Nic*>(getSimulation()->getModule(binder_->getOmnetId(masterId_))->getSubmodule("cellularNic")->getSubmodule("ip2nic"));
        enbIp2Nic->signalHandoverCompleteTarget(nodeId_,oldMaster);
    }
}

// TODO: ***reorganize*** method
void LtePhyUe::handleAirFrame(cMessage* msg)
{
    UserControlInfo* lteInfo = dynamic_cast<UserControlInfo*>(msg->removeControlInfo());

    if (useBattery_)
    {
        //TODO BatteryAccess::drawCurrent(rxAmount_, 0);
    }
    connectedNodeId_ = masterId_;
    LteAirFrame* frame = check_and_cast<LteAirFrame*>(msg);
    EV << "LtePhy: received new LteAirFrame with ID " << frame->getId() << " from channel" << endl;

    int sourceId = binder_->getOmnetId(lteInfo->getSourceId());
    if(sourceId == 0 )
    {
        // source has left the simulation
        delete msg;
        return;
    }

    // check if the air frame was sent on a correct carrier frequency
    double carrierFreq = lteInfo->getCarrierFrequency();
    LteChannelModel* channelModel = getChannelModel(carrierFreq);
    if (channelModel == NULL)
    {
        EV << "Received packet on carrier frequency not supported by this node. Delete it." << endl;
        delete lteInfo;
        delete frame;
        return;
    }

    //Update coordinates of this user
    if (lteInfo->getFrameType() == HANDOVERPKT)
    {
        // check if the message is on another carrier frequency or handover is already in process
        if (carrierFreq != primaryChannelModel_->getCarrierFrequency() || (handoverTrigger_ != nullptr && handoverTrigger_->isScheduled()))
        {
            EV << "Received handover packet on a different carrier frequency than the primary cell. Delete it." << endl;
            delete lteInfo;
            delete frame;
            return;
        }

        handoverHandler(frame, lteInfo);
        return;
    }

    // Check if the frame is for us ( MacNodeId matches )
    if (lteInfo->getDestId() != nodeId_)
    {
        EV << "ERROR: Frame is not for us. Delete it." << endl;
        EV << "Packet Type: " << phyFrameTypeToA((LtePhyFrameType)lteInfo->getFrameType()) << endl;
        EV << "Frame MacNodeId: " << lteInfo->getDestId() << endl;
        EV << "Local MacNodeId: " << nodeId_ << endl;
        delete lteInfo;
        delete frame;
        return;
    }

        /*
         * This could happen if the ue associates with a new master while the old one
         * already scheduled a packet for him: the packet is in the air while the ue changes master.
         * Event timing:      TTI x: packet scheduled and sent for UE (tx time = 1ms)
         *                     TTI x+0.1: ue changes master
         *                     TTI x+1: packet from old master arrives at ue
         */
    if (lteInfo->getSourceId() != masterId_)
    {
        EV << "WARNING: frame from an old master during handover: deleted " << endl;
        EV << "Source MacNodeId: " << lteInfo->getSourceId() << endl;
        EV << "Master MacNodeId: " << masterId_ << endl;
        delete frame;
        return;
    }

        // send H-ARQ feedback up
    if (lteInfo->getFrameType() == HARQPKT || lteInfo->getFrameType() == GRANTPKT || lteInfo->getFrameType() == RACPKT)
    {
        handleControlMsg(frame, lteInfo);
        return;
    }
    if ((lteInfo->getUserTxParams()) != nullptr)
    {
        int cw = lteInfo->getCw();
        if (lteInfo->getUserTxParams()->readCqiVector().size() == 1)
            cw = 0;
        double cqi = lteInfo->getUserTxParams()->readCqiVector()[cw];
        emit(averageCqiDl_, cqi);
        recordCqi(cqi, DL);
    }
    // apply decider to received packet
    bool result = true;
    RemoteSet r = lteInfo->getUserTxParams()->readAntennaSet();
    if (r.size() > 1)
    {
        // DAS
        for (RemoteSet::iterator it = r.begin(); it != r.end(); it++)
        {
            EV << "LtePhy: Receiving Packet from antenna " << (*it) << "\n";

            /*
             * On UE set the sender position
             * and tx power to the sender das antenna
             */

//            cc->updateHostPosition(myHostRef,das_->getAntennaCoord(*it));
            // Set position of sender
//            Move m;
//            m.setStart(das_->getAntennaCoord(*it));
            RemoteUnitPhyData data;
            data.txPower=lteInfo->getTxPower();
            data.m=getRadioPosition();
            frame->addRemoteUnitPhyDataVector(data);
        }
        // apply analog models For DAS
        result=channelModel->isErrorDas(frame,lteInfo);
    }
    else
    {
        result = channelModel->isError(frame,lteInfo);
    }

    // update statistics
    if (result)
        numAirFrameReceived_++;
    else
        numAirFrameNotReceived_++;

    EV << "Handled LteAirframe with ID " << frame->getId() << " with result "
       << ( result ? "RECEIVED" : "NOT RECEIVED" ) << endl;

    auto pkt = check_and_cast<inet::Packet *>(frame->decapsulate());

    // here frame has to be destroyed since it is no more useful
    delete frame;

    // attach the decider result to the packet as control info
    lteInfo->setDeciderResult(result);
    *(pkt->addTagIfAbsent<UserControlInfo>()) = *lteInfo;
    delete lteInfo;

    // send decapsulated message along with result control info to upperGateOut_
    send(pkt, upperGateOut_);

    if (getEnvir()->isGUI())
    updateDisplayString();
}

void LtePhyUe::handleUpperMessage(cMessage* msg)
{
//    if (useBattery_) {
//    TODO     BatteryAccess::drawCurrent(txAmount_, 1);
//    }

    auto pkt = check_and_cast<inet::Packet *>(msg);
    auto lteInfo = pkt->getTag<UserControlInfo>();

    MacNodeId dest = lteInfo->getDestId();
    if (dest != masterId_)
    {
        // UE is not sending to its master!!
        throw cRuntimeError("LtePhyUe::handleUpperMessage  Ue preparing to send message to %d instead of its master (%d)", dest, masterId_);
    }

    double carrierFreq = lteInfo->getCarrierFrequency();
    LteChannelModel* channelModel = getChannelModel(carrierFreq);
    if (channelModel == NULL)
        throw cRuntimeError("LtePhyUe::handleUpperMessage - Carrier frequency [%f] not supported by any channel model", carrierFreq);


    if (lteInfo->getFrameType() == DATAPKT && (channelModel->isUplinkInterferenceEnabled() || channelModel->isD2DInterferenceEnabled()))
    {
        // Store the RBs used for data transmission to the binder (for UL interference computation)
        RbMap rbMap = lteInfo->getGrantedBlocks();
        Remote antenna = MACRO;  // TODO fix for multi-antenna
        binder_->storeUlTransmissionMap(channelModel->getCarrierFrequency(), antenna, rbMap, nodeId_, mac_->getMacCellId(), this, UL);
    }

    if (lteInfo->getFrameType() == DATAPKT && lteInfo->getUserTxParams() != nullptr)
    {
        double cqi = lteInfo->getUserTxParams()->readCqiVector()[lteInfo->getCw()];
        if (lteInfo->getDirection() == UL)
        {
            emit(averageCqiUl_, cqi);
            recordCqi(cqi, UL);
        }
        else if (lteInfo->getDirection() == D2D)
            emit(averageCqiD2D_, cqi);
    }

    LtePhyBase::handleUpperMessage(msg);
}

double LtePhyUe::updateHysteresisTh(double v)
{
    if (hysteresisFactor_ == 0)
        return 0;
    else
        return v / hysteresisFactor_;
}

void LtePhyUe::deleteOldBuffers(MacNodeId masterId)
{
    /* Delete Mac Buffers */

    // delete macBuffer[nodeId_] at old master
    LteMacEnb *masterMac = check_and_cast<LteMacEnb *>(getMacByMacNodeId(masterId));
    masterMac->deleteQueues(nodeId_);

    // delete queues for master at this ue
    mac_->deleteQueues(masterId_);

    /* Delete Rlc UM Buffers */

    // delete UmTxQueue[nodeId_] at old master
    LteRlcUm *masterRlcUm = check_and_cast<LteRlcUm*>(getRlcByMacNodeId(masterId, UM));
    masterRlcUm->deleteQueues(nodeId_);

    // delete queues for master at this ue
    rlcUm_->deleteQueues(nodeId_);

    /* Delete PDCP Entities */
    // delete pdcpEntities[nodeId_] at old master
    LtePdcpRrcEnb* masterPdcp = check_and_cast<LtePdcpRrcEnb *>(getPdcpByMacNodeId(masterId));
    masterPdcp->deleteEntities(nodeId_);

    // delete queues for master at this ue
    pdcp_->deleteEntities(masterId_);
}

DasFilter* LtePhyUe::getDasFilter()
{
    return das_;
}

void LtePhyUe::sendFeedback(LteFeedbackDoubleVector fbDl, LteFeedbackDoubleVector fbUl, FeedbackRequest req)
{
    Enter_Method("SendFeedback");
    EV << "LtePhyUe: feedback from Feedback Generator" << endl;

    //Create a feedback packet
    auto fbPkt = makeShared<LteFeedbackPkt>();
    //Set the feedback
    fbPkt->setLteFeedbackDoubleVectorDl(fbDl);
    fbPkt->setLteFeedbackDoubleVectorDl(fbUl);
    fbPkt->setSourceNodeId(nodeId_);

    auto pkt = new Packet("feedback_pkt");
    pkt->insertAtFront(fbPkt);

    UserControlInfo* uinfo = new UserControlInfo();
    uinfo->setSourceId(nodeId_);
    uinfo->setDestId(masterId_);
    uinfo->setFrameType(FEEDBACKPKT);
    uinfo->setIsCorruptible(false);
    // create LteAirFrame and encapsulate a feedback packet
    LteAirFrame* frame = new LteAirFrame("feedback_pkt");
    frame->encapsulate(check_and_cast<cPacket*>(pkt));
    uinfo->feedbackReq = req;
    uinfo->setDirection(UL);
    simtime_t signalLength = TTI;
    uinfo->setTxPower(txPower_);
    // initialize frame fields

    frame->setSchedulingPriority(airFramePriority_);
    frame->setDuration(signalLength);

    uinfo->setCoord(getRadioPosition());

    //TODO access speed data Update channel index
//    if (coherenceTime(move.getSpeed())<(NOW-lastFeedback_)){
//        cellInfo_->channelIncrease(nodeId_);
//        cellInfo_->lambdaIncrease(nodeId_,1);
//    }
    lastFeedback_ = NOW;

    // send one feedback packet for each carrier
    std::map<double, LteChannelModel*>::iterator cit = channelModel_.begin();
    for (; cit != channelModel_.end(); ++cit)
    {
        double carrierFrequency = cit->first;
        LteAirFrame* carrierFrame = frame->dup();
        UserControlInfo* carrierInfo = uinfo->dup();
        carrierInfo->setCarrierFrequency(carrierFrequency);
        carrierFrame->setControlInfo(carrierInfo);

        EV << "LtePhy: " << nodeTypeToA(nodeType_) << " with id "
           << nodeId_ << " sending feedback to the air channel for carrier " << carrierFrequency << endl;
        sendUnicast(carrierFrame);
    }

    delete frame;
    delete uinfo;
}

void LtePhyUe::recordCqi(unsigned int sample, Direction dir)
{
    if (dir == DL)
    {
        cqiDlSamples_.push_back(sample);
        cqiDlSum_ += sample;
        cqiDlCount_++;
    }
    if (dir == UL)
    {
        cqiUlSamples_.push_back(sample);
        cqiUlSum_ += sample;
        cqiUlCount_++;
    }
}

double LtePhyUe::getAverageCqi(Direction dir)
{
    if (dir == DL)
    {
        if (cqiDlCount_ == 0)
            return 0;
        return (double)cqiDlSum_/cqiDlCount_;
    }
    if (dir == UL)
    {
        if (cqiUlCount_ == 0)
            return 0;
        return (double)cqiUlSum_/cqiUlCount_;
    }
    throw cRuntimeError("Direction %d is not handled.", dir);
}

double LtePhyUe::getVarianceCqi(Direction dir)
{
    double avgCqi = getAverageCqi(dir);
    double err, sum = 0;

    if (dir == DL)
    {
        for (auto it = cqiDlSamples_.begin(); it != cqiDlSamples_.end(); ++it)
        {
            err = avgCqi - *it;
            sum = (err * err);
        }
        return sum/cqiDlSamples_.size();
    }
    if (dir == UL)
    {
        for (auto it = cqiUlSamples_.begin(); it != cqiUlSamples_.end(); ++it)
        {
            err = avgCqi - *it;
            sum = (err * err);
        }
        return sum/cqiUlSamples_.size();
    }
    throw cRuntimeError("Direction %d is not handled.", dir);
}

void LtePhyUe::finish()
{
    if (getSimulation()->getSimulationStage() != CTX_FINISH)
    {
        // do this only at deletion of the module during the simulation

        // do this only if this PHY layer is connected to a serving base station
        if (masterId_ > 0)
        {
            // clear buffers
            deleteOldBuffers(masterId_);

            // amc calls
            LteAmc *amc = getAmcModule(masterId_);
            if (amc != nullptr)
            {
                amc->detachUser(nodeId_, UL);
                amc->detachUser(nodeId_, DL);
            }

            // binder call
            binder_->unregisterNextHop(masterId_, nodeId_);

            // cellInfo call
            cellInfo_->detachUser(nodeId_);
        }
    }
}
