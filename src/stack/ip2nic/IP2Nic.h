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

#ifndef __IP2NIC_H_
#define __IP2NIC_H_

#include <omnetpp.h>
#include <inet/networklayer/common/NetworkInterface.h>
#include "common/LteCommon.h"
#include "common/LteControlInfo.h"
#include "stack/handoverManager/LteHandoverManager.h"
#include "common/binder/Binder.h"
#include "stack/ip2nic/SplitBearersTable.h"
#include <array>

//adding
#include "stack/phy/ChannelModel/LteRealisticChannelModel.h"
#include "stack/phy/layer/LtePhyUe.h"
#include <stack/phy/layer/calParameter.h>
//#include "stack/ip2nic/Parameter_IP2Nic.h"

#include "stack/ip2nic/QoSManager.h"

class LteHandoverManager;

class QoSAwareAcSarsaRL;

class FederatedServer;



// a sort of five-tuple with only two elements (a two-tuple...), src and dst addresses
typedef std::pair<inet::Ipv4Address, inet::Ipv4Address> AddressPair;

/**
 *
 */


class IP2Nic : public omnetpp::cSimpleModule
{
    RanNodeType nodeType_;      // node type: can be ENODEB, GNODEB, UE

    // reference to the binder
    Binder* binder_;

    // LTE MAC node id of this node
    MacNodeId nodeId_;
    // NR MAC node id of this node (if enabled)
    MacNodeId nrNodeId_;

    // LTE MAC node id of this node's master
    MacNodeId masterId_;
    // NR MAC node id of this node's master (if enabled)
    MacNodeId nrMasterId_;

    /*
     * Handover support
     */

    // manager for the handover
    LteHandoverManager* hoManager_;
    // store the pair <ue,target_enb> for temporary forwarding of data during handover
    std::map<MacNodeId, MacNodeId> hoForwarding_;
    // store the UEs for temporary holding of data received over X2 during handover
    std::set<MacNodeId> hoHolding_;

    typedef std::list<inet::Packet*> IpDatagramQueue;
    std::map<MacNodeId, IpDatagramQueue> hoFromX2_;
    std::map<MacNodeId, IpDatagramQueue> hoFromIp_;

    bool ueHold_;
    IpDatagramQueue ueHoldFromIp_;

    /*
     * NR Dual Connectivity support
     */
    // enabler for dual connectivity
    bool dualConnectivityEnabled_;

    // for each connection exploiting Split Bearer,
    // keep trace of the number of packets sent down to the PDCP
    SplitBearersTable* sbTable_;

  protected:
    QoSAwareAcSarsaRL* QoSAwareAcSarsaRL_IP2Nic = nullptr;

    QoSManager* qosManager = nullptr;

    //FL Server
    //cModule* flServer = nullptr;
    FederatedServer* flServer = nullptr;
    //keep track of FL round #

    static constexpr int NUM_FL_CLUSTERS = 2;

    std::array<int, NUM_FL_CLUSTERS>
        lastAppliedGlobalRoundByCluster = {0, 0};

    int currentFlClusterId = -1;

    bool aggregationAppliedSinceLastReward = false;
    simtime_t lastFlUploadTime = 0;
    double flUploadInterval = 5.0;

    std::string basePath =
        "/home/mason/Research/Project_MultiRAT_TS_USRA/simu5G/simulations/NR/MultiRATHO_v5/results/";


    static std::ofstream rewardFile;
    static bool rewardFileOpened;
    static std::string currentRewardFilePath;

    static std::ofstream ratDistFile;
    static bool ratDistFileOpened;
    static std::string currentRatDistFilePath;


    /**
     * Handle packets from transport layer and forward them to the stack
     */
    void fromIpUe(inet::Packet * datagram);

    /**
     * Manage packets received from the stack
     * and forward them to transport layer.
     */
    virtual void prepareForIpv4(inet::Packet *datagram, const inet::Protocol *protocol = &inet::Protocol::ipv4);
    virtual void toIpUe(inet::Packet *datagram);
    virtual void fromIpBs(inet::Packet * datagram);
    virtual void toIpBs(inet::Packet * datagram);
    virtual void toStackBs(inet::Packet* datagram);
    virtual void toStackUe(inet::Packet* datagram);

    int getIntValueFile_IP2Nic(std::string filepath);
    double getDoubleValueFile_IP2Nic(const std::string& filename);

    /**
     * utility: set nodeType_ field
     *
     * @param s string containing the node type ("enodeb", "gnodeb", "ue")
     */
    void setNodeType(std::string s);

    /**
     * utility: print LteStackControlInfo fields
     *
     * @param ci LteStackControlInfo object
     */
    void printControlInfo(inet::Packet* pkt);
    void registerInterface();
    void registerMulticastGroups();

    // mark packet for using LTE, NR or split bearer
    //
    // In the current version, the Ip2Nic module of the master eNB (the UE) selects which path
    // to follow based on the Type of Service (TOS) field:
    // - use master eNB if tos < 10
    // - use secondary gNB if 10 <= tos < 20
    // - use split bearer if tos >= 20
    //
    // To change the policy, change the implementation of the Ip2Nic::markPacket() function
    //
    // TODO use a better policy


    virtual void initialize(int stage) override;
    virtual int numInitStages() const override { return inet::INITSTAGE_LAST; }
    virtual void handleMessage(omnetpp::cMessage *msg) override;
    virtual void finish() override;

    omnetpp::cGate *stackGateOut_;       // gate connecting IP2Nic module to cellular stack
    omnetpp::cGate *ipGateOut_;          // gate connecting IP2Nic module to network layer

    // corresponding entry for our interface
    inet::NetworkInterface* networkIf;

    int combinedNodeId = -1;

  public:
    QoSManager* getQoSManager() const { return qosManager; }

    //FL
    void loadGlobalModel(std::string filename);

    static constexpr int NUM_STATES = 16;

    struct MarkResult {
        bool ok;
        int ratType;    //0=NR, 1=LTE
    };
    bool waitingForFeedback = true;
    MarkResult markPacket(inet::Ptr<FlowControlInfo> ci);

    /*
     * Handover management at the BS side
     */
    void triggerHandoverSource(MacNodeId ueId, MacNodeId targetEnb);
    void triggerHandoverTarget(MacNodeId ueId, MacNodeId sourceEnb);
    void sendTunneledPacketOnHandover(inet::Packet* datagram, MacNodeId targetEnb);
    void receiveTunneledPacketOnHandover(inet::Packet* datagram, MacNodeId sourceEnb);
    void signalHandoverCompleteSource(MacNodeId ueId, MacNodeId targetEnb);
    void signalHandoverCompleteTarget(MacNodeId ueId, MacNodeId sourceEnb);

    /*
     * Handover management at the UE side
     */
    void triggerHandoverUe(MacNodeId newMasterId, bool isNr=false);
    void signalHandoverCompleteUe(bool isNr=false);

    std::string filePath_ip2nic = "/home/mason/Research/Project_MultiRAT_TS_Original/simu5G/src/DataFiles/";
    LtePhyUe* refLtePhyUe;
    MacNodeId nodeId, towerId = 1;
    double avg_rssi = 0;
    std::map<MacNodeId, std::vector<double>> averageRssiData;
//    const std::vector<double>& rssiValues;
    double getDataRSSI(std::string filename);
    std::pair<MacNodeId, double> getDataMinDistance(const std::string& filename, MacNodeId targetNodeId);
    std::pair<MacNodeId, double> getDataAvgRSSI(const std::string& filename, MacNodeId targetNodeId);
    std::pair<MacNodeId, double> getDataAvgTowerLoad(const std::string& filename, MacNodeId targetNodeId);
    MacNodeId combinedNodeId_IP2Nic = 0;
    MacNodeId combinedTowerId_IP2Nic = 0;
    void runACSARSA(const std::string& filename);
    void overWriteDoubleData(const std::string& filename, double value);
    double readRssiData(const std::string& filePath);
    std::pair<MacNodeId, double> findMaxRssiForNode(MacNodeId targetNodeId, double avgRssiValue);
    std::map<MacNodeId, std::vector<std::pair<MacNodeId, double>>> rssiMap;
    int towerId_max_rssi = 0;
    void performanceAnalysisIP2Nic();
    void determineSpeedCategoryIP2Nic(int netType);
    enum SpeedCategoryIP2Nic {
            SPEED_020IP2Nic,      // 0-20 km/h
            SPEED_2140IP2Nic,     // 21-40 km/h
            SPEED_4160IP2Nic,     // 41-60 km/h
            SPEED_6180IP2Nic,     // 61-80 km/h
            SPEED_81100IP2Nic,    // 81-100 km/h
            SPEED_101120IP2Nic,   // 101-120 km/h
            SPEED_121140IP2Nic,   // 121-140 km/h
            SPEED_141160IP2Nic,   // 141-160 km/h
            SPEED_160PLUSIP2Nic,  // 160+ km/h
            SPEED_COUNTIP2Nic     // Number of speed categories
    };
    SpeedCategoryIP2Nic categorizeSpeedIP2Nic(double vSpeed);

    int determineFlClusterId() const;

    void setCombinedNodeId(int id) { combinedNodeId = id; }
    int getCombinedNodeId() const { return combinedNodeId; }

    virtual ~IP2Nic();
};

#endif
