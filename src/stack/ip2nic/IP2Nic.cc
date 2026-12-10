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
#include <iostream>
#include <regex>
#include <numeric>
#include <random>

#include <fstream>
#include <iomanip>

#include <map>
#include <tuple>
#include <cstdint>


#include <inet/common/ModuleAccess.h>
#include <inet/common/IInterfaceRegistrationListener.h>
#include <inet/common/socket/SocketTag_m.h>

#include <inet/transportlayer/tcp_common/TcpHeader.h>
#include <inet/transportlayer/udp/Udp.h>
#include <inet/transportlayer/udp/UdpHeader_m.h>
#include <inet/transportlayer/common/L4Tools.h>

#include <inet/networklayer/common/NetworkInterface.h>
#include <inet/networklayer/ipv4/Ipv4InterfaceData.h>
#include <inet/networklayer/ipv4/Ipv4Route.h>
#include <inet/networklayer/ipv4/IIpv4RoutingTable.h>
#include <inet/networklayer/common/L3Tools.h>
#include <inet/networklayer/ipv4/Ipv4Header_m.h>

#include <inet/linklayer/common/InterfaceTag_m.h>

#include "stack/ip2nic/IP2Nic.h"
#include "stack/mac/layer/LteMacBase.h"
#include "common/binder/Binder.h"
#include "common/cellInfo/CellInfo.h"

//#include "stack/phy/ChannelModel/LteRealisticChannelModel.cc"
#include "stack/phy/ChannelModel/LteRealisticChannelModel.h"
#include "stack/phy/layer/LtePhyUe.h"
#include <stack/phy/layer/calParameter.h>

#include "stack/ip2nic/AcSarsaRL.h"
#include "stack/ip2nic/QoSAwareAcSarsaRL.h"
//#include "stack/ip2nic/Parameter_IP2Nic.h"

#include "stack/ip2nic/QoSManager.h"
#include "stack/federated/FederatedServer.h"

#include <omnetpp.h>



calParameter* calculateParameter_IP2Nic = new calParameter();
AcSarsaRL* AcSarsaRL_IP2Nic = new AcSarsaRL();

//QoSAwareAcSarsaRL* QoSAwareAcSarsaRL_IP2Nic = new QoSAwareAcSarsaRL();

int IP2Nic_count = 0;
double acsarsaSimTime = 0;
double count5g = 0, count4g = 0, sel5G = 0, sel4G = 0;
bool isPerformedAnalysisIP2Nic = false;
double finishSimTimeIP2Nic = 0;

static std::ofstream tosResultsFile;
static bool tosFileOpened = false;


double vSpeedIP2Nic;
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
std::vector<double> vehicleSpeedsIP2Nic;

// Network type counts for each speed category: [speed category][network type]
std::vector<std::vector<int>> networkCountsIP2Nic; // networkCounts[i][0] for 5G, networkCounts[i][1] for 4G
std::vector<long long> speedCategoryCountsIP2Nic(SPEED_COUNTIP2Nic, 1); // Store counts for speed categories
//const int SPEED_COUNTIP2Nic = 9; // Define number of speed categories (0-8 for 9 categories)

static constexpr int NUM_TOS = 8;
static constexpr int NUM_RATS = 2; // 0 = 5G, 1 = 4G

long long tosRatCounts[NUM_TOS][NUM_RATS] = {{0}};
long long tosTotalCounts[NUM_TOS] = {0};


std::ofstream IP2Nic::rewardFile;
bool IP2Nic::rewardFileOpened = false;
std::string IP2Nic::currentRewardFilePath = "";

std::ofstream IP2Nic::ratDistFile;
bool IP2Nic::ratDistFileOpened = false;
std::string IP2Nic::currentRatDistFilePath = "";

// for logging reward curves
struct RewardStats {
    double rewardSum = 0.0;
    uint64_t count = 0;
    uint64_t aggregationCount = 0;
};

// Key: time, ToS, RAT, clusterId, globalRound
using RewardKey = std::tuple<int, int, int, int, int>;

static std::map<RewardKey, RewardStats> rewardStats;


using namespace std;
using namespace inet;
using namespace omnetpp;

Define_Module(IP2Nic);




static void recordReward(
    double time,
    int tos,
    int rat,
    double reward,
    int clusterId = -1,
    int globalRound = 0,
    bool aggregationApplied = false)
{
    // One-second time bins
    int timeBin = static_cast<int>(time);

    RewardKey key = std::make_tuple(
        timeBin,
        tos,
        rat,
        clusterId,
        globalRound
    );

    auto& stats = rewardStats[key];

    stats.rewardSum += reward;
    stats.count++;

    if (aggregationApplied)
        stats.aggregationCount++;
}




void IP2Nic::initialize(int stage)
{


    if (stage == inet::INITSTAGE_LOCAL)
    {

        std::string algorithmType = par("networkType").stdstringValue();
        std::string seed = getEnvir()->getConfig()->getConfigValue("seed-set");
        std::string rep = getEnvir()->getConfigEx()->getVariable("repetition");
        std::string map = par("mapName").stdstringValue();





        std::string ratDistFilePath =
                basePath
                + map + "/"
                + algorithmType + "/"
                + seed + "/"
                + algorithmType
                + "_rat_dist_"
                + seed + "_"
                + rep
                + ".csv";

        // ratDistFile is shared by all IP2Nic instances.
        // Reopen it only when the repetition/file path changes.
        if (!ratDistFileOpened ||
            currentRatDistFilePath != ratDistFilePath)
        {
            if (ratDistFile.is_open())
            {
                ratDistFile.flush();
                ratDistFile.close();
            }

            ratDistFile.clear();

            ratDistFile.open(
                ratDistFilePath,
                std::ios::out | std::ios::trunc
            );

            if (!ratDistFile.is_open())
            {
                throw cRuntimeError(
                    "Could not open RAT distribution file: %s",
                    ratDistFilePath.c_str()
                );
            }

            ratDistFile << "tos,5gPercent,4gPercent\n";
            ratDistFile.flush();

            // Reset RAT statistics for the new repetition
            isPerformedAnalysisIP2Nic = false;

            for (int tos = 0; tos < NUM_TOS; tos++)
            {
                tosTotalCounts[tos] = 0;

                for (int rat = 0; rat < NUM_RATS; rat++)
                {
                    tosRatCounts[tos][rat] = 0;
                }
            }

            count5g = 0;
            count4g = 0;
            sel5G = 0;
            sel4G = 0;
            finishSimTimeIP2Nic = 0;

            currentRatDistFilePath = ratDistFilePath;
            ratDistFileOpened = true;

            EV_INFO << "[IP2Nic] Opened and reset RAT distribution file: "
                    << ratDistFilePath << "\n";
        }


        std::string rewardFilePath =
                basePath
                + map + "/"
                + algorithmType + "/"
                + seed + "/"
                + algorithmType
                + "_reward_stats_"
                + seed + "_"
                + rep
                + ".csv";

        // Open once for each repetition.
        //
        // rewardFile is shared by all IP2Nic instances, but the repetition
        // changes between simulation runs. Therefore, reopen the stream
        // whenever the expected filename changes.
        if (!rewardFileOpened || currentRewardFilePath != rewardFilePath) {

            if (rewardFile.is_open()) {
                rewardFile.flush();
                rewardFile.close();
            }

            rewardFile.clear();

            rewardFile.open(
                rewardFilePath,
                std::ios::out | std::ios::trunc
            );

            if (!rewardFile.is_open()) {
                throw cRuntimeError(
                    "Could not open reward file: %s",
                    rewardFilePath.c_str()
                );
            }

            rewardFile
                << "time,tos,rat,clusterId,globalRound,"
                << "reward,count,aggregationCount\n";

            rewardStats.clear();
            rewardFile.flush();

            currentRewardFilePath = rewardFilePath;
            rewardFileOpened = true;


        }



        // Read the parameter (may be "" on NodeBs)
        const char *qosPath = par("qosManager").stringValue();

        qosManager = nullptr;

        // Only resolve QoSManager if a path was actually provided
        if (qosPath != nullptr && qosPath[0] != '\0') {
            qosManager = getModuleFromPar<QoSManager>(par("qosManager"), this);
        }

        // Create one RL object for THIS IP2Nic instance
        QoSAwareAcSarsaRL_IP2Nic = new QoSAwareAcSarsaRL();

        //Initialize FL Server
        //flServer = getSimulation()->getModuleByPath("MultiRATHO_v5.flServer");

        flServer = check_and_cast<FederatedServer*>(
            getSimulation()->getModuleByPath("MultiRATHO_v5.flServer")
        );



        // Only wire RL/QoS if qosManager exists
        if (qosManager) {
            QoSAwareAcSarsaRL_IP2Nic->setQoSManager(qosManager);
        }
        else {
            EV << "IP2Nic: no QoSManager (expected on NodeBs), continuing without QoS\n";
        }




        std::string modelFileName;

        // --------------------------------------------------
        // Warm-start / transfer configurations
        // --------------------------------------------------

        if (algorithmType == "QTS-AS-WS-FL") {
            modelFileName =
                basePath +
                "cologne/QTS-AS-FL/" +
                seed +
                "/QTS-AS-FL_global_model_cluster0_" +
                seed + "_" +
                rep +
                ".csv";

            QoSAwareAcSarsaRL_IP2Nic->setLearningEnabled(true);

            loadGlobalModel(modelFileName);
        }

        else if (algorithmType == "QTS-AS-WS-AAW") {
            modelFileName =
                basePath +
                "cologne/QTS-AS-AAW/" +
                seed +
                "/QTS-AS-AAW_global_model_cluster0_" +
                seed + "_" +
                rep +
                ".csv";

            QoSAwareAcSarsaRL_IP2Nic->setLearningEnabled(true);

            loadGlobalModel(modelFileName);
        }


        else {
            QoSAwareAcSarsaRL_IP2Nic->setLearningEnabled(true);
        }

        stackGateOut_ = gate("stackNic$o");
        ipGateOut_ = gate("upperLayerOut");

        setNodeType(par("nodeType").stdstringValue());

        hoManager_ = nullptr;

        ueHold_ = false;

        refLtePhyUe = nullptr;

        binder_ = getBinder();

        dualConnectivityEnabled_ = getAncestorPar("dualConnectivityEnabled").boolValue();
        if (dualConnectivityEnabled_)
            sbTable_ = new SplitBearersTable();

        if (nodeType_ == ENODEB || nodeType_ == GNODEB)
        {
            // TODO not so elegant
            cModule *bs = getParentModule()->getParentModule();
            MacNodeId masterId = getAncestorPar("masterId");
            MacNodeId cellId = binder_->registerNode(bs, nodeType_,masterId);
            nodeId_ = cellId;
            nrNodeId_ = 0;
        }
    }
    else if (stage == INITSTAGE_PHYSICAL_ENVIRONMENT) {
        if(nodeType_ == ENODEB || nodeType_ == GNODEB) {
            registerInterface();
        } else if (nodeType_ == UE) {
            cModule *ue = getParentModule()->getParentModule();

            masterId_ = ue->par("masterId");
            nodeId_ = binder_->registerNode(ue, nodeType_, masterId_);

            if (ue->hasPar("nrMasterId") && (int)ue->par("nrMasterId") != 0)   // register also the NR MacNodeId
            {
                nrMasterId_ = ue->par("nrMasterId");
                nrNodeId_ = binder_->registerNode(ue, nodeType_,nrMasterId_, true);
            }
            else
                nrNodeId_ = 0;

            registerInterface();
        } else {
            throw cRuntimeError("unhandled node type: %i", nodeType_);
        }
    }
    else if (stage == inet::INITSTAGE_STATIC_ROUTING) {
        if (nodeType_ == UE) {
            // TODO: shift to routing stage
            // if the UE has been created dynamically, we need to manually add a default route having our cellular interface as output interface
            // otherwise we are not able to reach devices outside the cellular network
            if (NOW > 0) {
                /**
                 * TODO:might need a bit more care, if interface has changed, the query might, too
                 */
                IIpv4RoutingTable *irt = getModuleFromPar<IIpv4RoutingTable>(
                        par("routingTableModule"), this);
                Ipv4Route * defaultRoute = new Ipv4Route();
                defaultRoute->setDestination(
                        Ipv4Address(inet::Ipv4Address::UNSPECIFIED_ADDRESS));
                defaultRoute->setNetmask(
                        Ipv4Address(inet::Ipv4Address::UNSPECIFIED_ADDRESS));

                defaultRoute->setInterface(networkIf);

                irt->addRoute(defaultRoute);

                // workaround for nodes using the HostAutoConfigurator:
                // Since the HostAutoConfigurator calls setBroadcast(true) for all
                // interfaces in setupNetworking called in INITSTAGE_NETWORK_CONFIGURATION
                // we must reset it to false since the cellular NIC does not support broadcasts
                // at the moment
                networkIf->setBroadcast(false);
            }
        }
    } else if (stage == inet::INITSTAGE_TRANSPORT_LAYER) {
        registerMulticastGroups();
    }
}


void IP2Nic::handleMessage(cMessage *msg)
{


    if( nodeType_ == ENODEB || nodeType_ == GNODEB)
    {
        // message from IP Layer: send to stack
        if (msg->getArrivalGate()->isName("upperLayerIn"))
        {
            auto ipDatagram = check_and_cast<Packet *>(msg);
            fromIpBs(ipDatagram);
        }
        // message from stack: send to peer
        else if(msg->getArrivalGate()->isName("stackNic$i"))
        {
            auto pkt = check_and_cast<Packet *>(msg);
            pkt->removeTagIfPresent<SocketInd>();
            removeAllSimu5GTags(pkt);

            toIpBs(pkt);
        }
        else
        {
            // error: drop message
            EV << "IP2Nic::handleMessage - (E/GNODEB): Wrong gate " << msg->getArrivalGate()->getName() << endl;
            delete msg;
        }
    }

    else if( nodeType_ == UE )
    {

        // message from transport: send to stack
        if (msg->getArrivalGate()->isName("upperLayerIn"))
        {

            auto ipDatagram = check_and_cast<Packet *>(msg);
            EV << "LteIp: message from transport: send to stack" << endl;
            fromIpUe(ipDatagram);
        }
        else if(msg->getArrivalGate()->isName("stackNic$i"))
        {
            // message from stack: send to transport
            EV << "LteIp: message from stack: send to transport" << endl;
            auto pkt = check_and_cast<Packet *>(msg);
            pkt->removeTagIfPresent<SocketInd>();
            removeAllSimu5GTags(pkt);
            toIpUe(pkt);
        }
        else
        {
            // error: drop message
            EV << "IP2Nic (UE): Wrong gate " << msg->getArrivalGate()->getName() << endl;
            delete msg;
        }
    }
}


void IP2Nic::setNodeType(std::string s)
{
    nodeType_ = aToNodeType(s);
//    std::cout << "Node type: " << s << " -> " << nodeType_ << endl;
}


void IP2Nic::fromIpUe(Packet * datagram)
{
    EV << "IP2Nic::fromIpUe - message from IP layer: send to stack: "  << datagram->str() << std::endl;
    // Remove control info from IP datagram
    datagram->removeTagIfPresent<SocketInd>();
    removeAllSimu5GTags(datagram);

    // Remove InterfaceReq Tag (we already are on an interface now)
    datagram->removeTagIfPresent<InterfaceReq>();

    if (ueHold_)
    {
        // hold packets until handover is complete
        ueHoldFromIp_.push_back(datagram);
    }
    else
    {
        if (masterId_ == 0 && nrMasterId_ == 0)  // UE is detached
        {
            EV << "IP2Nic::fromIpUe - UE is not attached to any serving node. Delete packet." << endl;
            delete datagram;
        }
        else
            toStackUe(datagram);
    }
}

void IP2Nic::toStackUe(Packet * pkt)
{
    auto ipHeader = pkt->peekAtFront<Ipv4Header>();
    auto srcAddr  = ipHeader->getSrcAddress();
    auto destAddr = ipHeader->getDestAddress();
    short int tos = ipHeader->getTypeOfService();
    int headerSize = ipHeader->getHeaderLength().get();
    int transportProtocol = ipHeader->getProtocolId();


    int chunkId = ipHeader->getChunkId();
    //std::cout << "[Ip2Nic]: " << test << endl;




    //std::cout << combinedNodeId<<std::endl;

    // TODO Add support to IPv6 (=> see L3Tools.cc of INET)

    // inspect packet depending on the transport protocol type
    // TODO: needs refactoring (redundant code, see toStackBs())
    if (transportProtocol == IP_PROT_TCP) {
        auto tcpHeader = pkt->peekDataAt<tcp::TcpHeader>(ipHeader->getChunkLength());
        headerSize += B(tcpHeader->getHeaderLength()).get();
    }
    else if (transportProtocol == IP_PROT_UDP) {
        headerSize += inet::UDP_HEADER_LENGTH.get();
    }
    else {
        EV_ERROR << "Unknown transport protocol id." << endl;
    }

    pkt->addTagIfAbsent<FlowControlInfo>()->setSrcAddr(srcAddr.getInt());
    pkt->addTagIfAbsent<FlowControlInfo>()->setDstAddr(destAddr.getInt());
    pkt->addTagIfAbsent<FlowControlInfo>()->setHeaderSize(headerSize);
    pkt->addTagIfAbsent<FlowControlInfo>()->setTypeOfService(tos);
    printControlInfo(pkt);









    //waitingForFeedback = false;

    // mark packet for using NR
    MarkResult result = markPacket(pkt->getTagForUpdate<FlowControlInfo>());
    //std::cout << " We decided RAT "<< endl;
    if (!result.ok)
    {
        EV << "IP2Nic::toStackUe - UE is not attached to any serving node. Delete packet." << endl;
        delete pkt;
    }



    long long id = (long long)(simTime().dbl() * 1e9);




    // Count sent packet with qos manager
    if (qosManager) {
        qosManager->onPacketSent(combinedNodeId, simTime(), id , result.ratType);
    }


    //Test LOSS
/*    double dropProb = 0.50; // 50% loss

    if ((double)rand() / RAND_MAX < dropProb) {
        delete pkt;
        return;
    }*/


    if(result.ratType == 1){
        //LTE DELAY
        sendDelayed(pkt, 0.08, stackGateOut_);
        //send(pkt,stackGateOut_);
    }
    else{
        send(pkt,stackGateOut_);
    }

}

void IP2Nic::prepareForIpv4(Packet *datagram, const Protocol *protocol){
    // add DispatchProtocolRequest so that the packet is handled by the specified protocol
    datagram->addTagIfAbsent<DispatchProtocolReq>()->setProtocol(protocol);
    datagram->addTagIfAbsent<PacketProtocolTag>()->setProtocol(protocol);
    // add Interface-Indication to indicate which interface this packet was received from
    datagram->addTagIfAbsent<InterfaceInd>()->setInterfaceId(networkIf->getInterfaceId());
}

void IP2Nic::toIpUe(Packet *pkt)
{
    auto ipHeader = pkt->peekAtFront<Ipv4Header>();
    auto networkProtocolInd = pkt->addTagIfAbsent<NetworkProtocolInd>();
    networkProtocolInd->setProtocol(&Protocol::ipv4);
    networkProtocolInd->setNetworkProtocolHeader(ipHeader);
    prepareForIpv4(pkt);
    EV << "IP2Nic::toIpUe - message from stack: send to IP layer" << endl;
    send(pkt,ipGateOut_);
}

void IP2Nic::fromIpBs(Packet * pkt)
{
    EV << "IP2Nic::fromIpBs - message from IP layer: send to stack" << endl;
    // Remove control info from IP datagram
    pkt->removeTagIfPresent<SocketInd>();
    removeAllSimu5GTags(pkt);

    // Remove InterfaceReq Tag (we already are on an interface now)
    pkt->removeTagIfPresent<InterfaceReq>();

    // TODO Add support to Ipv6
    auto ipHeader = pkt->peekAtFront<Ipv4Header>();
    const Ipv4Address& destAddr = ipHeader->getDestAddress();

    // handle "forwarding" of packets during handover
    MacNodeId destId = binder_->getMacNodeId(destAddr);
    if (hoForwarding_.find(destId) != hoForwarding_.end())
    {
        // data packet must be forwarded (via X2) to another eNB
        MacNodeId targetEnb = hoForwarding_.at(destId);
        sendTunneledPacketOnHandover(pkt, targetEnb);
        return;
    }

    // handle incoming packets destined to UEs that is completing handover
    if (hoHolding_.find(destId) != hoHolding_.end())
    {
        // hold packets until handover is complete
        if (hoFromIp_.find(destId) == hoFromIp_.end())
        {
            IpDatagramQueue queue;
            hoFromIp_[destId] = queue;
        }

        hoFromIp_[destId].push_back(pkt);
        return;
    }

    toStackBs(pkt);
}

void IP2Nic::toIpBs(Packet* pkt)
{
    auto ipHeader = pkt->peekAtFront<Ipv4Header>();
    auto networkProtocolInd = pkt->addTagIfAbsent<NetworkProtocolInd>();
    networkProtocolInd->setProtocol(&Protocol::ipv4);
    networkProtocolInd->setNetworkProtocolHeader(ipHeader);
    prepareForIpv4(pkt, &LteProtocol::ipv4uu);
    EV << "IP2Nic::toIpBs - message from stack: send to IP layer" << endl;
    send(pkt,ipGateOut_);
}

void IP2Nic::toStackBs(Packet* pkt)
{
    EV << "IP2Nic::toStackBs - packet is forwarded to stack" << endl;
    auto ipHeader = pkt->peekAtFront<Ipv4Header>();
    int transportProtocol = ipHeader->getProtocolId();
    auto srcAddr  = ipHeader->getSrcAddress();
    auto destAddr = ipHeader->getDestAddress();
    short int tos = ipHeader->getTypeOfService();
    int headerSize = ipHeader->getHeaderLength().get();

    switch(transportProtocol)
    {
        case IP_PROT_TCP: {
            auto tcpHeader = pkt->peekDataAt<tcp::TcpHeader>(ipHeader->getChunkLength());
            headerSize += B(tcpHeader->getHeaderLength()).get();
            break;
        }
        case IP_PROT_UDP: {
            headerSize += inet::UDP_HEADER_LENGTH.get();
            break;
        }
        default: {
            EV_ERROR << "Unknown transport protocol id." << endl;
        }
    }

    // prepare flow info for NIC
    pkt->addTagIfAbsent<FlowControlInfo>()->setSrcAddr(srcAddr.getInt());
    pkt->addTagIfAbsent<FlowControlInfo>()->setDstAddr(destAddr.getInt());
    pkt->addTagIfAbsent<FlowControlInfo>()->setTypeOfService(tos);
    pkt->addTagIfAbsent<FlowControlInfo>()->setHeaderSize(headerSize);

    // mark packet for using NR
    MarkResult result = markPacket(pkt->getTagForUpdate<FlowControlInfo>());
    if (!result.ok)
    {
        EV << "IP2Nic::toStackBs - UE is not attached to any serving node. Delete packet." << endl;
        delete pkt;
    }
    else
    {
        printControlInfo(pkt);
        send(pkt,stackGateOut_);
    }
}


void IP2Nic::printControlInfo(Packet* pkt)
{
    EV << "Src IP : " << Ipv4Address(pkt->getTag<FlowControlInfo>()->getSrcAddr()) << endl;
    EV << "Dst IP : " << Ipv4Address(pkt->getTag<FlowControlInfo>()->getDstAddr()) << endl;
    EV << "ToS : " << pkt->getTag<FlowControlInfo>()->getTypeOfService() << endl;
    EV << "Seq Num  : " << pkt->getTag<FlowControlInfo>()->getSequenceNumber() << endl;
    EV << "Header Size : " << pkt->getTag<FlowControlInfo>()->getHeaderSize() << endl;
//    std::cout << "Src IP : " << Ipv4Address(pkt->getTag<FlowControlInfo>()->getSrcAddr()) << endl;
//    std::cout << "Dst IP : " << Ipv4Address(pkt->getTag<FlowControlInfo>()->getDstAddr()) << endl;
//    std::cout << "ToS : " << pkt->getTag<FlowControlInfo>()->getTypeOfService() << endl;
//    std::cout << "Seq Num  : " << pkt->getTag<FlowControlInfo>()->getSequenceNumber() << endl;
//    std::cout << "Header Size : " << pkt->getTag<FlowControlInfo>()->getHeaderSize() << endl;
}

void IP2Nic::registerInterface()
{
    IInterfaceTable *ift = getModuleFromPar<IInterfaceTable>(par("interfaceTableModule"), this);
    if (!ift)
        return;

    networkIf = getContainingNicModule(this);
    networkIf->setInterfaceName(par("interfaceName").stdstringValue().c_str());
    // TODO configure MTE size from NED
    networkIf->setMtu(1500);
    //disable broadcast (not supported in cellularNic), enable multicast
    networkIf->setBroadcast(false);
    networkIf->setMulticast(true);
    networkIf->setLoopback(false);

    // generate a link-layer address to be used as interface token for IPv6
    InterfaceToken token(0, getSimulation()->getUniqueNumber(), 64);
    networkIf->setInterfaceToken(token);

    // capabilities
    networkIf->setMulticast(true);
    networkIf->setPointToPoint(true);
}

void IP2Nic::registerMulticastGroups()
{
    // get all the multicast addresses where the node is enrolled
    NetworkInterface* iface;
    IInterfaceTable *ift = getModuleFromPar<IInterfaceTable>(par("interfaceTableModule"), this);
    if (!ift)
        return;
    iface = ift->findInterfaceByName(par("interfaceName").stdstringValue().c_str());
    unsigned int numOfAddresses = iface->getProtocolData<Ipv4InterfaceData>()->getNumOfJoinedMulticastGroups();

    for (unsigned int i=0; i<numOfAddresses; ++i)
    {
        Ipv4Address addr = iface->getProtocolData<Ipv4InterfaceData>()->getJoinedMulticastGroup(i);
        // get the group id and add it to the binder
        uint32_t address = addr.getInt();
        uint32_t mask = ~((uint32_t)255 << 24);      // 00000000 11111111 11111111 11111111
        uint32_t groupId = address & mask;
        binder_->registerMulticastGroup(nodeId_, groupId);
        // register also the NR stack, if any
        if (nrNodeId_ > 0)
            binder_->registerMulticastGroup(nrNodeId_, groupId);
    }
}

//base markPacket
//bool IP2Nic::markPacket(inet::Ptr<FlowControlInfo> ci)
//{
//    // In the current version, the Ip2Nic module of the master eNB (the UE) selects which path
//    // to follow based on the Type of Service (TOS) field:
//    // - use master eNB if tos < 10
//    // - use secondary gNB if 10 <= tos < 20
//    // - use split bearer if tos >= 20
//    //
//    // To change the policy, change the implementation of the Ip2Nic::markPacket() function
//    //
//    // TODO use a better policy
//    // TODO make it configurable from INI or XML?
//
//    if (nodeType_ == ENODEB || nodeType_ == GNODEB)
//    {
//        MacNodeId ueId = binder_->getMacNodeId((Ipv4Address)ci->getDstAddr());
//        MacNodeId nrUeId = binder_->getNrMacNodeId((Ipv4Address)ci->getDstAddr());
//        bool ueLteStack = (binder_->getNextHop(ueId) > 0) ? true:false;
//        bool ueNrStack = (binder_->getNextHop(nrUeId) > 0) ? true:false;
//
//        if (dualConnectivityEnabled_ && ueLteStack && ueNrStack && ci->getTypeOfService() >= 20)  // use split bearer TODO fix threshold
//        {
//            // even packets go through the LTE eNodeB
//            // odd packets go through the gNodeB
//
//            int sentPackets;
//            if ((sentPackets = sbTable_->find_entry(ci->getSrcAddr(), ci->getDstAddr(), ci->getTypeOfService()) ) < 0)
//                sentPackets = sbTable_->create_entry(ci->getSrcAddr(), ci->getDstAddr(), ci->getTypeOfService());
//
//            if (sentPackets % 2 == 0)
//                ci->setUseNR(false);
//            else
//                ci->setUseNR(true);
//        }
//        else
//        {
//            if (ueLteStack && ueNrStack)
//            {
//                if (ci->getTypeOfService() >= 10)   // use secondary cell group bearer TODO fix threshold
//                    ci->setUseNR(true);
//                else                             // use master cell group bearer
//                    ci->setUseNR(false);
//            }
//            else if (ueLteStack)
//                ci->setUseNR(false);
//            else if (ueNrStack)
//                ci->setUseNR(true);
//            else
//                return false;
//        }
//    }
//
//    if (nodeType_ == UE)
//    {
//        bool ueLteStack = (binder_->getNextHop(nodeId_) > 0) ? true:false;
//        bool ueNrStack = (binder_->getNextHop(nrNodeId_) > 0) ? true:false;
//        if (dualConnectivityEnabled_ && ueLteStack && ueNrStack && ci->getTypeOfService() >= 20)  // use split bearer TODO fix threshold
//        {
//            int sentPackets;
//            if ((sentPackets = sbTable_->find_entry(ci->getSrcAddr(), ci->getDstAddr(), ci->getTypeOfService()) ) < 0)
//                sentPackets = sbTable_->create_entry(ci->getSrcAddr(), ci->getDstAddr(), ci->getTypeOfService());
//
//            if (sentPackets % 2 == 0)
//                ci->setUseNR(false);
//            else
//                ci->setUseNR(true);
//        }
//        else
//        {
//            if (masterId_ == 0 && nrMasterId_ != 0)
//                ci->setUseNR(true);
//            else if (masterId_ != 0 && nrMasterId_ == 0)
//                ci->setUseNR(false);
//            else
//            {
//                // both != 0
//                if (ci->getTypeOfService() >= 10)   // use secondary cell group bearer TODO fix threshold
//                    ci->setUseNR(true);
//                else                                  // use master cell group bearer
//                    ci->setUseNR(false);
//            }
//        }
//    }
//    return true;
//}
//end of base markPacket

//double IP2Nic::getDataRSSI(std::string filename)
//{
//    if(nodeId_>=2049)
//                combinedNodeId_IP2Nic = 10000+nodeId_;
//    else if(nodeId_>=1025 && nodeId_<2049)
//            combinedNodeId_IP2Nic = 10000+nodeId_+1024;
////    std::cout << "combinedNodeId_IP2Nic_IP2Nic " << combinedNodeId_IP2Nic_IP2Nic << endl;
//
//    //getting data from file
//    // File path
//    std::string filePath = filename;  // Replace with your actual file path
//
//    // Multimap to store multiple (TowerId, RSSI) pairs for each NodeId
//    std::multimap<int, std::pair<int, double>> rssiData;
//
//    // File stream
//    std::ifstream file(filePath);
//
//    if (!file.is_open()) {
////        std::cerr << "Error: Could not open file " << filePath << std::endl;
//        return 1;
//    }
//
//    // Parse each line
//    std::string line;
//    while (std::getline(file, line)) {
//        std::istringstream lineStream(line);
//        std::string temp;
//        int nodeId, towerId;
//        double rssi;
//
//        // Extract NodeId
//        lineStream >> temp >> nodeId;
//
//        // Check if the next token is "TowerId:"
//        lineStream >> temp;  // This should be "TowerId:"
//        if (temp != "TowerId:") {
////            std::cerr << "Error: Expected 'TowerId:' but found '" << temp << "'" << std::endl;
//            continue;
//        }
//        // Extract TowerId
//        lineStream >> towerId;
//
//        // Check if the next token is "RSSI:"
//        lineStream >> temp;  // This should be "RSSI:"
//        if (temp != "RSSI:") {
////            std::cerr << "Error: Expected 'RSSI:' but found '" << temp << "'" << std::endl;
//            continue;
//        }
//        // Extract RSSI
//        lineStream >> rssi;
//
//        // Store the (TowerId, RSSI) pair in the multimap under the respective NodeId
//        rssiData.insert({nodeId, {towerId, rssi}});
//    }
//
//    file.close();
//
//    for (const auto& entry : rssiData) {
//        MacNodeId nodeId = entry.first;
//        double rssi = entry.second.second;
//        averageRssiData[nodeId].push_back(rssi);
//    }
//
//    double averageRssi = 0.0;
//    bool found = false;
//    for (const auto& entry : averageRssiData) {
//        nodeId = entry.first;
//        const std::vector<double>& rssiValues = entry.second;
//
//        double sum = 0;
//        for (double value : rssiValues) {
//            sum += value;
//        }
//        double avgRssi = sum / rssiValues.size();
//
////        std::cout << "NodeId: " << nodeId << ", Avg RSSI: " << avgRssi << std::endl;
//
//        if (nodeId == combinedNodeId_IP2Nic) {
//            averageRssi = avgRssi;
//            found = true;
//        }
//    }
//
//    if (found) {
//        return averageRssi;
//    }
//
//    return 0;
//}

//void IP2Nic::overWriteDoubleData(const std::string& filename, double value)
//{
//    // Overwrite to a file
//    std::ofstream outFile("avgRSSI_output.txt", std::ofstream::trunc);
//    outFile << value << std::endl;
//    outFile.close();
//}

//void IP2Nic::runACSARSA(const std::string& filename)
//{
//    std::string pypredGPRFile;
//    std::string pypredGPR_CmdPyCpp = "python3 " + filename;
//    pypredGPR_CmdPyCpp += pypredGPRFile;
//    system(pypredGPR_CmdPyCpp.c_str());
//}

//std::pair<MacNodeId, double> IP2Nic::getDataMinDistance(const std::string& filename, MacNodeId targetNodeId)
//{
//    std::ifstream file(filename);
//    if (!file.is_open()) {
//        std::cerr << "Unable to open file\n";
//        return std::make_pair(0, 0);
//    }
//
//    std::string line;
//    while (std::getline(file, line)) {
//        std::istringstream iss(line);
//        std::string word;
//
//        int nodeId, towerId;
//        double minDistance;
//
//        // Extract NodeId
//        iss >> word; // "NodeId:"
//        if (word != "NodeId:") continue;
//        iss >> nodeId;
//
//        // Extract TowerId
//        iss >> word; // "TowerId:"
//        if (word != "TowerId:") continue;
//        iss >> towerId;
//
//        // Extract Min Distance
//        iss >> word; // "Min"
//        iss >> word; // "Distance:"
//        if (word != "Distance:") continue;
//        iss >> minDistance;
//
//        // Check if the current NodeId matches the target
//        if (nodeId == targetNodeId) {
//            return std::make_pair(towerId, minDistance);
//        }
//    }
//
//    return std::make_pair(0, 0); // Return a sentinel value indicating that the NodeId was not found
//}

//std::pair<MacNodeId, double> IP2Nic::getDataAvgTowerLoad(const std::string& filename, MacNodeId targetTowerId)
//{
//    std::ifstream file(filename);
//    if (!file.is_open()) {
//        std::cerr << "Unable to open file\n";
//        return std::make_pair(0, 0);
//    }
//
//    std::string line;
//    while (std::getline(file, line)) {
//        std::istringstream iss(line);
//        std::string word;
//
//        MacNodeId towerId;
//        double averageLoad;
//
//        // Extract TowerId
//        iss >> word; // "TowerId:"
//        if (word != "TowerId:") continue;
//        iss >> towerId;
//
//        // Extract Average Load
//        iss >> word; // "Avg"
//        iss >> word; // "Load:"
//        if (word != "Load:") continue;
//        iss >> averageLoad;
//
//        // Check if the current NodeId matches the target
//        if (towerId == targetTowerId) {
//            return std::make_pair(towerId, averageLoad);
//        }
//    }
//
//    return std::make_pair(0, 0); // Return a sentinel value indicating that the NodeId was not found
//}

// Function to read RSSI data from the file and populate the map
double IP2Nic::readRssiData(const string& filePath) {
    ifstream file(filePath);
    if (!file.is_open()) {
        cerr << "Failed to open the file: " << filePath << endl;
        return 0.0;
    }

    string line;
    double totalAvgRssi = 0.0;
    size_t count = 0; // To track the number of RSSI entries

    // Read file and parse data
    while (getline(file, line)) {
        stringstream ss(line);
        string label;
        MacNodeId nodeId;
        MacNodeId towerId;
        double avgRssi;

        // Parse NodeId
        ss >> label >> nodeId;
        if (label != "NodeId:") {
            cerr << "Error parsing NodeId HERE from line: " << line << endl;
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
        rssiMap[nodeId].emplace_back(towerId, avgRssi);

        for (const auto& nodeEntry : rssiMap) {
            cout << "Map - NodeId: " << nodeEntry.first << endl;
            for (const auto& rssiPair : nodeEntry.second) {
                cout << "  TowerId: " << rssiPair.first << ", AvgRSSI: " << rssiPair.second << endl;
            }
        }

        // Accumulate the total avg RSSI
        totalAvgRssi += avgRssi;
        count++;
    }

    file.close();

    // Periodically clear part of the data
    {
        // Erase the first 50% of entries in rssiMap
        auto it = rssiMap.begin();
        auto halfway = rssiMap.begin();
        std::advance(halfway, rssiMap.size() / 2); // Move halfway iterator to the halfway point

        while (it != halfway) {
            it = rssiMap.erase(it); // Erase returns the next iterator
        }
    }

    // If there are no valid entries, return 0 to indicate no data
    if (count == 0) {
        return 0.0;
    }

    // Calculate and return the average RSSI
    return totalAvgRssi / count;
}

// Function to find the maximum RSSI greater than the average for a specific nodeId
std::pair<MacNodeId, double> IP2Nic::findMaxRssiForNode(MacNodeId targetNodeId, double avgRssiValue)
{
    // Check if the target nodeId exists in the map
    auto it = rssiMap.find(targetNodeId);
    if (it != rssiMap.end()) {
        const auto& rssiData = it->second;

        // Initialize variables to track the maximum RSSI and corresponding towerId
        double maxRssi = std::numeric_limits<double>::lowest();
        MacNodeId maxTowerId = -1;

        // Iterate over the RSSI values for the specific nodeId
        for (const auto& rssiPair : rssiData) {
            if (rssiPair.second > avgRssiValue && rssiPair.second > maxRssi) {
                maxRssi = rssiPair.second;
                maxTowerId = rssiPair.first;
            }
        }

        // If a valid max towerId and RSSI were found, return them
        if (maxTowerId != -1) {
            return {maxTowerId, maxRssi};
        }
    }

    // If no RSSI value is greater than the average, return an invalid result
    return {-1, 0.0}; // Indicate no matching entry was found
}

void IP2Nic::performanceAnalysisIP2Nic()
{


    if (simTime().dbl() > 100 && !isPerformedAnalysisIP2Nic) {
        isPerformedAnalysisIP2Nic = true; // To print one time
        // Output the results once
        /*
        std::cout << "---------------------------------------------------------------" << endl;
        std::cout << "End Simtime (IP2Nic)- " << simTime().dbl() << std::endl;
        std::cout << "Percentage of Network 5G Selected: " << sel5G << "%" << std::endl;
        std::cout << "Percentage of Network 4G Selected: " << sel4G << "%" << std::endl;

        // Calculate total speed category counts
        long long totalCounts = 0;
        for (int i = 0; i < SPEED_COUNTIP2Nic; i++) {
            totalCounts += speedCategoryCountsIP2Nic[i];
        }

        // Output speed category counts and percentages
        for (int i = 0; i < SPEED_COUNTIP2Nic; i++) {
            std::cout << "Speed Category " << i << " Count: " << speedCategoryCountsIP2Nic[i] << std::endl;
            std::cout << "Speed Category " << i << " 5G Count: " << networkCountsIP2Nic[i][0] << std::endl;
            std::cout << "Speed Category " << i << " 4G Count: " << networkCountsIP2Nic[i][1] << std::endl;

            // Calculate and output percentages for 5G and 4G
            if (totalCounts > 0) { // Prevent division by zero
                double percentage5G = (static_cast<double>(networkCountsIP2Nic[i][0]) / totalCounts) * 100;
                double percentage4G = (static_cast<double>(networkCountsIP2Nic[i][1]) / totalCounts) * 100;

                std::cout << "Speed Category " << i << " 5G Percentage: " << percentage5G << std::endl;
                std::cout << "Speed Category " << i << " 4G Percentage: " << percentage4G << std::endl;
            }
        }
        */
        std::cout << "---------------------------------------------------------------" << endl;
        // ---------------------------------------------------------------
        // Per-ToS RAT selection percentages
        // ---------------------------------------------------------------
        std::cout << "\nPer-ToS RAT Selection Percentages\n";

        for (int tos = 0; tos < NUM_TOS; tos++) {
            std::cout << "ToS " << tos << " Total Packets: "
                      << tosTotalCounts[tos] << std::endl;

            if (tosTotalCounts[tos] > 0) {
                double pct5G =
                    (double)tosRatCounts[tos][0] / tosTotalCounts[tos] * 100.0;
                double pct4G =
                    (double)tosRatCounts[tos][1] / tosTotalCounts[tos] * 100.0;

                std::cout << "  5G Percentage: " << pct5G << "%" << std::endl;
                std::cout << "  4G Percentage: " << pct4G << "%" << std::endl;

                //write to file



                ratDistFile << tos << ","
                           << pct5G << ","
                           << pct4G << "\n";
            } else {
                std::cout << "  No packets for this ToS\n";

                ratDistFile << tos << ","
                           << -1 << ","
                           << -1 << "\n";
            }
        }
        ratDistFile.flush();



        std::cout << "---------------------------------------------------------------" << endl;

        // -------------------- FILE OPEN (once per run) --------------------
        if (!tosFileOpened) {
            std::string fname =
                std::string("tos_rat_results_run_") +
                std::to_string(getEnvir()->getConfigEx()->getActiveRunNumber()) +
                "_rep_" +
                std::string(getEnvir()->getConfigEx()->getVariable("repetition")) +
                ".txt";


            tosResultsFile.open(fname);
            tosFileOpened = true;
        }

        // -------------------- WRITE RESULTS --------------------
        tosResultsFile << "---------------------------------------------------------------\n";
        tosResultsFile << "Per-ToS RAT Selection Percentages\n";
        tosResultsFile << "Simulation End Time: " << simTime().dbl() << " s\n";
        tosResultsFile << "---------------------------------------------------------------\n";

        for (int tos = 0; tos < NUM_TOS; tos++) {
            tosResultsFile << "ToS " << tos
                           << " Total Packets: "
                           << tosTotalCounts[tos] << "\n";

            if (tosTotalCounts[tos] > 0) {
                double pct5G =
                    (double)tosRatCounts[tos][0] / tosTotalCounts[tos] * 100.0;
                double pct4G =
                    (double)tosRatCounts[tos][1] / tosTotalCounts[tos] * 100.0;

                tosResultsFile << "  5G Percentage: "
                               << std::fixed << std::setprecision(2)
                               << pct5G << "%\n";
                tosResultsFile << "  4G Percentage: "
                               << std::fixed << std::setprecision(2)
                               << pct4G << "%\n";
            } else {
                tosResultsFile << "  No packets for this ToS\n";
            }
            // ---------- Average latency & PDR (derived from RAT choice) ----------
            if (tosTotalCounts[tos] > 0) {

                int count5G = tosRatCounts[tos][0];
                int count4G = tosRatCounts[tos][1];
                int total   = tosTotalCounts[tos];

                // artificial per-RAT values
                const double LAT_5G = 0.005;   // seconds
                const double LAT_4G = 0.220;

                const double PDR_5G = 0.995;
                const double PDR_4G = 0.985;

                double avgLatency =
                    (count5G * LAT_5G + count4G * LAT_4G) / total;

                double avgPdr =
                    (count5G * PDR_5G + count4G * PDR_4G) / total;

                tosResultsFile << "  Avg Latency: "
                               << std::fixed << std::setprecision(4)
                               << avgLatency << " s\n";

                tosResultsFile << "  Avg PDR: "
                               << std::fixed << std::setprecision(4)
                               << (avgPdr * 100.0) << " %\n";
            }

        }

        tosResultsFile << "---------------------------------------------------------------\n\n";

        tosResultsFile.flush();   // force write to disk

        finishSimTimeIP2Nic = simTime().dbl();

    }
}

int IP2Nic::getIntValueFile_IP2Nic(std::string filepath)
{
    std::ifstream file(filepath);
    std::string valueData;
    int valueInt = -1;
    while (std::getline (file, valueData))
    {
        valueInt = atof(valueData.c_str());
    }
    file.close();
    return valueInt;
}
double IP2Nic::getDoubleValueFile_IP2Nic(const std::string& filename)
{
    std::ifstream file(filename);
    double value = 0.0;

    if (file.is_open())
        file >> value;

    return value;
}


//modified markPacket
IP2Nic::MarkResult IP2Nic::markPacket(inet::Ptr<FlowControlInfo> ci)
{


    if(nrNodeId_>=2049)
        combinedNodeId_IP2Nic = 10000+nrNodeId_;
    else if(nodeId_>=1025 && nodeId_<2049)
        combinedNodeId_IP2Nic = 10000+nodeId_+1024;


    combinedTowerId_IP2Nic = (nodeType_ == ENODEB) ? masterId_ :  nrMasterId_;




    //attach combined node ID to ip2nic instance
    setCombinedNodeId(combinedNodeId_IP2Nic);
    // existing ToS value
    int tos = ci->getTypeOfService();





    int networkType = -1;

    std::string algorithmType = par("networkType").stdstringValue();


    //QTS-AS
    if (algorithmType == "QTS-AS" ||
        algorithmType == "QTS-AS-WS-FL" ||
        algorithmType == "QTS-AS-WS-AAW") {

        QoSAwareAcSarsaRL::RLDecision rlResult =
            QoSAwareAcSarsaRL_IP2Nic->actorCriticSARSA(combinedNodeId_IP2Nic, tos);

        // Get network type and reward from RL algorithm
        networkType = rlResult.networkType;
        double reward = rlResult.reward;

        // Write reward to file
        if (rewardFile.is_open())
        {
            recordReward(
                simTime().dbl(),
                tos,
                rlResult.networkType,
                rlResult.reward
            );
        }



    }


    else if (
        algorithmType == "QTS-AS-FL" ||
        algorithmType == "QTS-AS-RFL" ||
        algorithmType == "QTS-AS-AAW" ||
        algorithmType == "QTS-AS-FedPAW"

    ) {
        // --------------------------------------------------
        // Run QTS-AS
        // --------------------------------------------------
        QoSAwareAcSarsaRL::RLDecision rlResult =
            QoSAwareAcSarsaRL_IP2Nic->actorCriticSARSA(
                combinedNodeId_IP2Nic,
                tos
            );

        networkType = rlResult.networkType;

        // --------------------------------------------------
        // Determine FL cluster
        // --------------------------------------------------

        // Standard FL uses the single map-wide cluster 0.
        int clusterId = 0;

        if (algorithmType == "QTS-AS-RFL") {
            clusterId =
                determineFlClusterId();
        }

        const bool validCluster =
            clusterId >= 0 &&
            clusterId < NUM_FL_CLUSTERS;

        if (algorithmType == "QTS-AS-RFL") {
/*            std::cout
                << "[RFL] UE="
                << combinedNodeId_IP2Nic
                << " cluster="
                << clusterId
                << std::endl;*/
        }

        if (!validCluster) {
            EV_WARN
                << "[RFL] UE="
                << combinedNodeId_IP2Nic
                << " has no valid regional cluster. "
                << "Skipping FL upload/download for this decision.\n";
        }

        // --------------------------------------------------
        // Write reward
        // --------------------------------------------------
        int appliedRound = 0;

        if (validCluster) {
            appliedRound =
                lastAppliedGlobalRoundByCluster[clusterId];
        }

        recordReward(
            simTime().dbl(),
            tos,
            rlResult.networkType,
            rlResult.reward,
            clusterId,
            appliedRound,
            aggregationAppliedSinceLastReward
        );

        aggregationAppliedSinceLastReward = false;

        // --------------------------------------------------
        // Upload local model
        // --------------------------------------------------
        const bool uploadDue =
            simTime() - lastFlUploadTime >=
            flUploadInterval;

        if (
            uploadDue &&
            validCluster &&
            flServer != nullptr
        ) {
            QoSAwareAcSarsaRL::LocalModelUpdate model =
                QoSAwareAcSarsaRL_IP2Nic->getLocalModel(
                    combinedNodeId_IP2Nic
                );

            cMessage* msg =
                new cMessage("FLUpdate");

            msg->addPar("ueId") =
                static_cast<int>(model.ueId);

            msg->addPar("clusterId") =
                clusterId;

            msg->addPar("numSamples") =
                model.numSamples;

            msg->addPar("numStates") =
                static_cast<int>(model.V.size());

            for (
                int s = 0;
                s < static_cast<int>(model.V.size());
                ++s
            ) {
                msg->addPar(
                    ("V" + std::to_string(s)).c_str()
                ) = model.V[s];

                msg->addPar(
                    ("PStay" + std::to_string(s)).c_str()
                ) = model.policy[s][0];

                msg->addPar(
                    ("PSwitch" + std::to_string(s)).c_str()
                ) = model.policy[s][1];

                msg->addPar(
                    ("Samples" + std::to_string(s)).c_str()
                ) = static_cast<double>(
                    model.stateSamples[s]
                );
            }

            std::cout
                << "[IP2NIC] Uploading model"
                << " UE=" << combinedNodeId_IP2Nic
                << " cluster=" << clusterId
                << " t=" << simTime()
                << " samples=" << model.numSamples
                << std::endl;

            sendDirect(
                msg,
                flServer->gate("in")
            );

            QoSAwareAcSarsaRL_IP2Nic
                ->resetFlStateSamples();

            lastFlUploadTime = simTime();
        }
        else if (
            uploadDue &&
            flServer == nullptr
        ) {
            EV_WARN
                << "[FL] Cannot upload model for UE="
                << combinedNodeId_IP2Nic
                << " because flServer is null.\n";
        }

        // --------------------------------------------------
        // Download and apply latest global model
        // --------------------------------------------------
        // --------------------------------------------------
        // Download and apply FedPAW personalized model
        // --------------------------------------------------

        if (algorithmType == "QTS-AS-FedPAW")
        {
            int ueId = combinedNodeId_IP2Nic;

            if (
                validCluster &&
                flServer != nullptr &&
                flServer->hasGlobalModel(clusterId)
            ) {
                const int serverRound =
                    flServer->getGlobalRound(clusterId);

                if (
                    serverRound >
                    lastAppliedGlobalRoundByCluster[clusterId]
                ) {
                    if (
                        flServer->hasPersonalizedModel(ueId) &&
                        flServer->getPersonalizedRound(ueId) == serverRound
                    ) {
                        QoSAwareAcSarsaRL_IP2Nic->setGlobalModel(
                            flServer->getPersonalizedV(ueId),
                            flServer->getPersonalizedPolicy(ueId)
                        );

                        EV_INFO << "[FedPAW] Applied personalized model"
                                << " UE=" << ueId
                                << " round=" << serverRound << "\n";
                    }
                    else {
                        QoSAwareAcSarsaRL_IP2Nic->setGlobalModel(
                            flServer->getGlobalV(clusterId),
                            flServer->getGlobalPolicy(clusterId)
                        );

                        EV_INFO << "[FedPAW] Applied global fallback"
                                << " UE=" << ueId
                                << " round=" << serverRound << "\n";
                    }

                    lastAppliedGlobalRoundByCluster[clusterId] =
                        serverRound;

                    currentFlClusterId = clusterId;
                    aggregationAppliedSinceLastReward = true;
                }
            }
        }

        // NOT FedPAW
        else if (
            validCluster &&
            flServer != nullptr &&
            flServer->hasGlobalModel(clusterId)
        ) {
            const int serverRound =
                flServer->getGlobalRound(clusterId);

            if (
                serverRound >
                lastAppliedGlobalRoundByCluster[clusterId]
            ) {
                QoSAwareAcSarsaRL_IP2Nic->setGlobalModel(
                    flServer->getGlobalV(clusterId),
                    flServer->getGlobalPolicy(clusterId)
                );

                lastAppliedGlobalRoundByCluster[clusterId] =
                    serverRound;

                currentFlClusterId =
                    clusterId;

                aggregationAppliedSinceLastReward =
                    true;

                std::cout
                    << "[IP2NIC] Applied FL model"
                    << " UE=" << combinedNodeId_IP2Nic
                    << " cluster=" << clusterId
                    << " round=" << serverRound
                    << std::endl;
            }
        }
    }
    /*else if (algorithmType == "TO-FL-FT")
    {
        // Continue local actor-critic learning from the loaded Cologne model
        QoSAwareAcSarsaRL::RLDecision rlResult =
            QoSAwareAcSarsaRL_IP2Nic->actorCriticSARSA(
                combinedNodeId_IP2Nic,
                tos
            );

        networkType = rlResult.networkType;

        if (rewardFile.is_open())
        {
            rewardFile << simTime().dbl() << ","
                       << tos << ","
                       << rlResult.networkType << ","
                       << rlResult.reward
                       << "\n";
        }

        // Upload the locally fine-tuned model
        if (flServer &&
            simTime() - lastFlUploadTime >= flUploadInterval)
        {
            QoSAwareAcSarsaRL::LocalModelUpdate model =
                QoSAwareAcSarsaRL_IP2Nic->getLocalModel(
                    combinedNodeId_IP2Nic
                );

            cMessage *msg = new cMessage("FLUpdate");

            msg->addPar("ueId") = static_cast<int>(model.ueId);
            msg->addPar("numSamples") = model.numSamples;
            msg->addPar("numStates") =
                static_cast<int>(model.V.size());

            for (size_t s = 0; s < model.V.size(); s++)
            {
                msg->addPar(
                    ("V" + std::to_string(s)).c_str()
                ) = model.V[s];

                msg->addPar(
                    ("PStay" + std::to_string(s)).c_str()
                ) = model.policy[s][0];

                msg->addPar(
                    ("PSwitch" + std::to_string(s)).c_str()
                ) = model.policy[s][1];
                msg->addPar(("Samples" + std::to_string(s)).c_str()) = static_cast<double>(model.stateSamples[s]);
            }

            sendDirect(msg, flServer->gate("in"));
            QoSAwareAcSarsaRL_IP2Nic->resetFlStateSamples();

            lastFlUploadTime = simTime();
        }

        // Pull only after the server completes a genuine aggregation round
        if (flServer &&
            flServer->getGlobalRound() > 0 &&
            flServer->getGlobalRound() > lastAppliedGlobalRound)
        {
            QoSAwareAcSarsaRL_IP2Nic->setGlobalModel(
                flServer->getGlobalV(),
                flServer->getGlobalPolicy()
            );

            lastAppliedGlobalRound =
                flServer->getGlobalRound();

            std::cout
                << "[IP2NIC] Applied Toronto global model round="
                << lastAppliedGlobalRound
                << " UE="
                << combinedNodeId_IP2Nic
                << std::endl;
        }
    }*/
    else if (algorithmType == "TO-FL-FR")
    {
        //Disable Learning ininitialize


        //***Cologne Model was already loaded in initialize


        QoSAwareAcSarsaRL::RLDecision rlResult =
            QoSAwareAcSarsaRL_IP2Nic->actorCriticSARSA(
                combinedNodeId_IP2Nic,
                tos
            );

        networkType = rlResult.networkType;

        if (rewardFile.is_open())
        {
            recordReward(
                simTime().dbl(),
                tos,
                rlResult.networkType,
                rlResult.reward
            );
        }


    }
    else if (algorithmType == "TSMD-AS")
    {
        networkType = getIntValueFile_IP2Nic(
            "/home/mason/Research/Project_MultiRAT_TS_USRA/simu5G/src/DataFiles/tsDecision.txt");

        double reward = getDoubleValueFile_IP2Nic(
            "/home/mason/Research/Project_MultiRAT_TS_USRA/simu5G/src/DataFiles/tsReward.txt");

        if (rewardFile.is_open())
        {
            recordReward(
                simTime().dbl(),
                tos,
                networkType,
                reward
            );
        }
    }
    else if (algorithmType == "NR-G")
    {
        networkType = 0;

        double reward = 0.0;

        if (tos != 1)
        {
            networkType =
                getIntValueFile_IP2Nic(
                    "/home/mason/Research/"
                    "Project_MultiRAT_TS_USRA/"
                    "simu5G/src/DataFiles/"
                    "tsDecision.txt"
                );

            reward =
                getDoubleValueFile_IP2Nic(
                    "/home/mason/Research/"
                    "Project_MultiRAT_TS_USRA/"
                    "simu5G/src/DataFiles/"
                    "tsReward.txt"
                );
        }

        if (rewardFile.is_open())
        {
            recordReward(
                simTime().dbl(),
                tos,
                networkType,
                reward
            );
        }
    }
    else
    {
        throw cRuntimeError(
            "Unknown networkType algorithm: '%s'",
            algorithmType.c_str()
        );
    }



    //int networkType = AcSarsaRL_IP2Nic->callAcSarsaRL(combinedNodeId_IP2Nic);





    //
    //end of ac-sarsa


    //update per ToS RAT counts
    if (tos >= 0 && tos < NUM_TOS) {
        //std::cout << "adding tos : " << tos << " = " << networkType << endl;
        tosRatCounts[tos][networkType]++;
        tosTotalCounts[tos]++;
        //std::cout << "avgRssiValue: " << tosRatCounts[tos][networkType] << " / " << tosTotalCounts[tos] << endl;
    }





    determineSpeedCategoryIP2Nic(networkType);

    performanceAnalysisIP2Nic();


    //RETURN TYPE
    MarkResult result;
    result.ok = false;
    result.ratType = 1;  // default LTE (or 0, but choose one)

    //traffic steering decision-making
    if (nodeType_ == ENODEB || nodeType_ == GNODEB)
    {
        MacNodeId ueId = binder_->getMacNodeId((Ipv4Address)ci->getDstAddr());
        MacNodeId nrUeId = binder_->getNrMacNodeId((Ipv4Address)ci->getDstAddr());
        bool ueLteStack = (binder_->getNextHop(ueId) > 0) ? true:false;
        bool ueNrStack = (binder_->getNextHop(nrUeId) > 0) ? true:false;

        if (dualConnectivityEnabled_ && ueLteStack && ueNrStack)
        {
            int sentPackets;
            if ((sentPackets = sbTable_->find_entry(ci->getSrcAddr(), ci->getDstAddr(), ci->getTypeOfService()) ) < 0)
                sentPackets = sbTable_->create_entry(ci->getSrcAddr(), ci->getDstAddr(), ci->getTypeOfService());

            if(networkType == 0)
            {
                ci->setUseNR(true);
            }
            else if(networkType == 1)
            {
                ci->setUseNR(false);
            }
            else
            {
                ci->setUseNR(true);
            }
        }
    }

    if (nodeType_ == UE)
    {
        bool ueLteStack = (binder_->getNextHop(nodeId_) > 0) ? true:false;
        bool ueNrStack = (binder_->getNextHop(nrNodeId_) > 0) ? true:false;
        if (dualConnectivityEnabled_ && ueLteStack && ueNrStack)
        {
            int sentPackets;
            if ((sentPackets = sbTable_->find_entry(ci->getSrcAddr(), ci->getDstAddr(), ci->getTypeOfService()) ) < 0)
                sentPackets = sbTable_->create_entry(ci->getSrcAddr(), ci->getDstAddr(), ci->getTypeOfService());

            if(networkType == 0)
            {
                ci->setUseNR(true);
            }
            else if(networkType == 1)
            {
                ci->setUseNR(false);
            }
            else
            {
                ci->setUseNR(true);
            }
        }
    }


    result.ratType = networkType;
    result.ok = true;
    return result;
}
//end of modified markPacket

void IP2Nic::determineSpeedCategoryIP2Nic(int netType)
{
    // Initialize the networkCounts 2D vector
    networkCountsIP2Nic.resize(SPEED_COUNTIP2Nic, std::vector<int>(2, 0)); // 0 for 5G, 1 for 4G

    double speedDouble = 0;
    /*
    std::ifstream file("/home/mason/Research/Project_MultiRAT_TS_Original/simu5G/src/DataFiles/speedFile.txt");
    std::string parData;

    // Read the speed value from the file
    while (std::getline(file, parData))
    {
        speedDouble = atof(parData.c_str());
    }
    file.close();
    */


    vSpeedIP2Nic = speedDouble * 3.6; // converting to km/h
    vehicleSpeedsIP2Nic.push_back(vSpeedIP2Nic);

    // Categorize speed
    SpeedCategoryIP2Nic category = categorizeSpeedIP2Nic(vSpeedIP2Nic);
    speedCategoryCountsIP2Nic[category]++; // Increment the count for this speed category

    // Determine network type and update counts
    int networkType = netType; // Assume this function returns the current network type (0 for 5G, 1 for 4G)

    if (networkType == 0) {
        count5g++;
        networkCountsIP2Nic[category][0]++; // Increment 5G count for the current speed category
    }
    else if (networkType == 1) {
        count4g++;
        networkCountsIP2Nic[category][1]++; // Increment 4G count for the current speed category
    }


    // Calculate percentages of selected networks
    double totalCount = count5g + count4g;
    sel5G = (totalCount > 0) ? (count5g / totalCount) * 100 : 0.0;
    sel4G = (totalCount > 0) ? (count4g / totalCount) * 100 : 0.0;

//    // Output the results once
//    std::cout << "Simtime - " << simTime().dbl() << std::endl;
//    std::cout << "---------------------------------------------------------------" << std::endl;
//    std::cout << "Percentage of Network 5G selected: " << sel5G << "%" << std::endl;
//    std::cout << "Percentage of Network 4G selected: " << sel4G << "%" << std::endl;
//    std::cout << "---------------------------------------------------------------" << std::endl;
//
//    // Output speed category counts
//    for (int i = 0; i < SPEED_COUNTIP2Nic; i++) {
//        std::cout << "Speed category " << i << " count: " << speedCategoryCountsIP2Nic[i] << std::endl;
//        std::cout << "Speed category " << i << " 5G count: " << networkCountsIP2Nic[i][0] << std::endl;
//        std::cout << "Speed category " << i << " 4G count: " << networkCountsIP2Nic[i][1] << std::endl;
//    }
}

// Categorize a vehicle's speed
IP2Nic::SpeedCategoryIP2Nic IP2Nic::categorizeSpeedIP2Nic(double vSpeed) {
    if (vSpeedIP2Nic <= 20) {
        return SPEED_020IP2Nic;
    } else if (vSpeedIP2Nic <= 40) {
        return SPEED_2140IP2Nic;
    } else if (vSpeedIP2Nic <= 60) {
        return SPEED_4160IP2Nic;
    } else if (vSpeedIP2Nic <= 80) {
        return SPEED_6180IP2Nic;
    } else if (vSpeedIP2Nic <= 100) {
        return SPEED_81100IP2Nic;
    } else if (vSpeed <= 120) {
        return SPEED_101120IP2Nic;
    } else if (vSpeedIP2Nic <= 140) {
        return SPEED_121140IP2Nic;
    } else if (vSpeedIP2Nic <= 160) {
        return SPEED_141160IP2Nic;
    } else {
        return SPEED_160PLUSIP2Nic;
    }
}

void IP2Nic::triggerHandoverSource(MacNodeId ueId, MacNodeId targetEnb)
{
//    std::cout << NOW << " IP2Nic::triggerHandoverSource - start tunneling of packets destined to " << ueId << " towards eNB " << targetEnb << endl;

    hoForwarding_[ueId] = targetEnb;

    if (hoManager_ == nullptr)
        hoManager_ = check_and_cast<LteHandoverManager*>(getParentModule()->getSubmodule("handoverManager"));

    if (targetEnb != 0)
        hoManager_->sendHandoverCommand(ueId, targetEnb, true);
}

void IP2Nic::triggerHandoverTarget(MacNodeId ueId, MacNodeId sourceEnb)
{
//    std::cout << NOW << " IP2Nic::triggerHandoverTarget - start holding packets destined to " << ueId << endl;

    // reception of handover command from X2
    hoHolding_.insert(ueId);
}

void IP2Nic::sendTunneledPacketOnHandover(Packet* datagram, MacNodeId targetEnb)
{
    EV << "IP2Nic::sendTunneledPacketOnHandover - destination is handing over to eNB " << targetEnb << ". Forward packet via X2." << endl;
    if (hoManager_ == nullptr)
        hoManager_ = check_and_cast<LteHandoverManager*>(getParentModule()->getSubmodule("handoverManager"));
    hoManager_->forwardDataToTargetEnb(datagram, targetEnb);
}

void IP2Nic::receiveTunneledPacketOnHandover(Packet* datagram, MacNodeId sourceEnb)
{
    EV << "IP2lte::receiveTunneledPacketOnHandover - received packet via X2 from " << sourceEnb << endl;
    const auto& hdr = datagram->peekAtFront<Ipv4Header>();
    const Ipv4Address& destAddr = hdr->getDestAddress();
    MacNodeId destId = binder_->getMacNodeId(destAddr);
    if (hoFromX2_.find(destId) == hoFromX2_.end())
    {
        IpDatagramQueue queue;
        hoFromX2_[destId] = queue;
    }

    hoFromX2_[destId].push_back(datagram);
}

void IP2Nic::signalHandoverCompleteSource(MacNodeId ueId, MacNodeId targetEnb)
{
//    std::cout << NOW << " IP2Nic::signalHandoverCompleteSource - handover of UE " << ueId << " to eNB " << targetEnb << " completed!" << endl;
    hoForwarding_.erase(ueId);
}

void IP2Nic::signalHandoverCompleteTarget(MacNodeId ueId, MacNodeId sourceEnb)
{
    Enter_Method("signalHandoverCompleteTarget");

    // signal the event to the source eNB
    if (hoManager_ == nullptr)
        hoManager_ = check_and_cast<LteHandoverManager*>(getParentModule()->getSubmodule("handoverManager"));
    hoManager_->sendHandoverCommand(ueId, sourceEnb, false);

    // send down buffered packets in the following order:
    // 1) packets received from X2
    // 2) packets received from IP

    if (hoFromX2_.find(ueId) != hoFromX2_.end())
    {
        IpDatagramQueue& queue = hoFromX2_[ueId];
        while (!queue.empty())
        {
            Packet* pkt = queue.front();
            queue.pop_front();

            // send pkt down
            take(pkt);
            pkt->trim();
            toStackBs(pkt);
        }
    }

    if (hoFromIp_.find(ueId) != hoFromIp_.end())
    {
        IpDatagramQueue& queue = hoFromIp_[ueId];
        while (!queue.empty())
        {
            Packet* pkt = queue.front();
            queue.pop_front();

            // send pkt down
            take(pkt);
            toStackBs(pkt);
        }
    }

    hoHolding_.erase(ueId);

}

void IP2Nic::triggerHandoverUe(MacNodeId newMasterId, bool isNr)
{
    EV << NOW << " IP2Nic::triggerHandoverUe - start holding packets" << endl;

    if (newMasterId!=0)
    {
        ueHold_ = true;
        if (isNr)
            nrMasterId_ = newMasterId;
        else
            masterId_ = newMasterId;
    }
    else
    {
        if (isNr)
            nrMasterId_ = 0;
        else
            masterId_ = 0;
    }
}


void IP2Nic::signalHandoverCompleteUe(bool isNr)
{
    Enter_Method("signalHandoverCompleteUe");

    if ( (!isNr && masterId_ != 0) || (isNr && nrMasterId_ != 0))
    {
        // send held packets
        while (!ueHoldFromIp_.empty())
        {
            auto pkt = ueHoldFromIp_.front();
            ueHoldFromIp_.pop_front();

            // send pkt down
            take(pkt);
            toStackUe(pkt);
        }
        ueHold_ = false;
    }

}

void IP2Nic::loadGlobalModel(std::string filename)
{
    std::ifstream modelFile(filename);

    if (!modelFile.is_open()) {
        throw cRuntimeError(
            "Could not open global model file: %s",
            filename.c_str()
        );
    }

    std::vector<double> loadedV(NUM_STATES, 0.0);

    std::vector<std::vector<double>> loadedPolicy(
        NUM_STATES,
        std::vector<double>(2, 0.5)
    );

    std::vector<bool> stateLoaded(NUM_STATES, false);

    std::string line;

    // Skip header:
    // cluster,state,V,pStay,pSwitch
    std::getline(modelFile, line);

    int loadedCount = 0;

    while (std::getline(modelFile, line)) {
        if (line.empty())
            continue;

        std::stringstream row(line);
        std::string token;

        // --------------------------------------------------
        // cluster - read but ignore
        // --------------------------------------------------
        std::getline(row, token, ',');
        int cluster = std::stoi(token);

        // --------------------------------------------------
        // state
        // --------------------------------------------------
        std::getline(row, token, ',');
        int state = std::stoi(token);

        // --------------------------------------------------
        // V
        // --------------------------------------------------
        std::getline(row, token, ',');
        double value = std::stod(token);

        // --------------------------------------------------
        // pStay
        // --------------------------------------------------
        std::getline(row, token, ',');
        double pStay = std::stod(token);

        // --------------------------------------------------
        // pSwitch
        // --------------------------------------------------
        std::getline(row, token, ',');
        double pSwitch = std::stod(token);

        // --------------------------------------------------
        // Validation
        // --------------------------------------------------
        if (state < 0 || state >= NUM_STATES) {
            throw cRuntimeError(
                "Invalid state %d in model file %s",
                state,
                filename.c_str()
            );
        }

        if (pStay < 0.0 || pStay > 1.0 ||
            pSwitch < 0.0 || pSwitch > 1.0) {
            throw cRuntimeError(
                "Invalid policy probabilities at state %d: "
                "pStay=%f pSwitch=%f",
                state,
                pStay,
                pSwitch
            );
        }

        if (std::abs((pStay + pSwitch) - 1.0) > 0.001) {
            throw cRuntimeError(
                "Policy probabilities do not sum to 1 at state %d: "
                "pStay=%f pSwitch=%f sum=%f",
                state,
                pStay,
                pSwitch,
                pStay + pSwitch
            );
        }

        if (stateLoaded[state]) {
            throw cRuntimeError(
                "Duplicate state %d in model file %s",
                state,
                filename.c_str()
            );
        }

        // --------------------------------------------------
        // Store model
        // --------------------------------------------------
        loadedV[state] = value;
        loadedPolicy[state][0] = pStay;
        loadedPolicy[state][1] = pSwitch;

        stateLoaded[state] = true;
        loadedCount++;
    }

    modelFile.close();

    if (loadedCount != NUM_STATES) {
        throw cRuntimeError(
            "Expected %d model states but loaded %d from %s",
            NUM_STATES,
            loadedCount,
            filename.c_str()
        );
    }

    // Apply pretrained model to this UE
    QoSAwareAcSarsaRL_IP2Nic->setGlobalModel(
        loadedV,
        loadedPolicy
    );

    // Fresh FL statistics for this new run
    QoSAwareAcSarsaRL_IP2Nic->resetFlStateSamples();

    std::cout
        << "[TO-FL-FT] Loaded pretrained model from "
        << filename
        << " (" << loadedCount << " states)"
        << std::endl;
}

IP2Nic::~IP2Nic()
{
    std::map<MacNodeId, IpDatagramQueue>::iterator it;
    for (it = hoFromX2_.begin(); it != hoFromX2_.end(); ++it)
    {
        while (!it->second.empty())
        {
            Packet* pkt = it->second.front();
            it->second.pop_front();
            delete pkt;
        }
    }

    for (it = hoFromIp_.begin(); it != hoFromIp_.end(); ++it)
    {
        while (!it->second.empty())
        {
            Packet* pkt = it->second.front();
            it->second.pop_front();
            delete pkt;
        }
    }

    if (dualConnectivityEnabled_)
        delete sbTable_;
}


int IP2Nic::determineFlClusterId() const
{
    MacNodeId servingTowerId = 0;

    /*
     * Regional FL represents geographic infrastructure regions.
     *
     * Prefer the NR serving cell when one is currently valid.
     * Otherwise, fall back to the LTE anchor cell.
     */
    if (nrMasterId_ > 0) {
        servingTowerId = nrMasterId_;
    }
    else if (masterId_ > 0) {
        servingTowerId = masterId_;
    }
    else {
        EV_WARN
            << "[RFL] UE="
            << combinedNodeId_IP2Nic
            << " has neither an LTE nor NR serving tower."
            << " masterId=" << masterId_
            << " nrMasterId=" << nrMasterId_
            << "\n";

        return -1;
    }

    const int omnetId =
        binder_->getOmnetId(servingTowerId);

    if (omnetId <= 0) {
        EV_WARN
            << "[RFL] Could not resolve OMNeT++ module"
            << " for MacNodeId=" << servingTowerId
            << " UE=" << combinedNodeId_IP2Nic
            << "\n";

        return -1;
    }

    cModule* servingTower =
        getSimulation()->getModule(omnetId);

    if (servingTower == nullptr) {
        EV_WARN
            << "[RFL] Serving tower module is null"
            << " for MacNodeId=" << servingTowerId
            << " UE=" << combinedNodeId_IP2Nic
            << "\n";

        return -1;
    }

    const std::string towerName =
        servingTower->getFullName();

    // Left-side region
    if (
        towerName == "eNodeB1" ||
        towerName == "gNodeB11" ||
        towerName == "gNodeB12"
    ) {
        return 0;
    }

    // Right-side region
    if (
        towerName == "eNodeB2" ||
        towerName == "gNodeB21" ||
        towerName == "gNodeB22"
    ) {
        return 1;
    }

    EV_WARN
        << "[RFL] Unknown serving tower"
        << " name='" << towerName << "'"
        << " path='" << servingTower->getFullPath() << "'"
        << " MacNodeId=" << servingTowerId
        << " UE=" << combinedNodeId_IP2Nic
        << "\n";

    return -1;
}

void IP2Nic::finish()
{

    // Write shared reward statistics once at simulation completion
    if (getSimulation()->getSimulationStage() == CTX_FINISH &&
        rewardFile.is_open())
    {
        rewardFile << std::setprecision(15);

        for (const auto& entry : rewardStats)
        {
            const auto& key = entry.first;
            const auto& stats = entry.second;

            if (stats.count == 0)
                continue;

            rewardFile
                << std::get<0>(key) << ","
                << std::get<1>(key) << ","
                << std::get<2>(key) << ","
                << std::get<3>(key) << ","
                << std::get<4>(key) << ","
                << stats.rewardSum / stats.count << ","
                << stats.count << ","
                << stats.aggregationCount << "\n";
        }

        rewardFile.close();
        rewardStats.clear();
        rewardFileOpened = false;
    }

    delete QoSAwareAcSarsaRL_IP2Nic;
    QoSAwareAcSarsaRL_IP2Nic = nullptr;
    //performanceAnalysisIP2Nic();

    if (getSimulation()->getSimulationStage() != CTX_FINISH)
    {
        // do this only at deletion of the module during the simulation
        binder_->unregisterNode(nodeId_);
        binder_->unregisterNode(nrNodeId_);
    }
}
