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

#ifndef _LTE_VOIPRECEIVER_H_
#define _LTE_VOIPRECEIVER_H_

#include <list>
#include <string.h>

#include <omnetpp.h>

#include <inet/networklayer/common/L3AddressResolver.h>
#include <inet/transportlayer/contract/udp/UdpSocket.h>

#include "apps/voip/VoipPacket_m.h"

#include "stack/ip2nic/QoSManager.h"

class VoIPReceiver : public omnetpp::cSimpleModule
{
    inet::UdpSocket socket;

    ~VoIPReceiver();

    int emodel_Ie_;
    int emodel_Bpl_;
    int emodel_A_;
    double emodel_Ro_;

    typedef std::list<VoipPacket*> PacketsList;
    PacketsList mPacketsList_;
    PacketsList mPlayoutQueue_;
    unsigned int mCurrentTalkspurt_;
    unsigned int mBufferSpace_;
    omnetpp::simtime_t mSamplingDelta_;
    omnetpp::simtime_t mPlayoutDelay_;

    bool mInit_;

    unsigned int totalRcvdBytes_;
    omnetpp::simtime_t warmUpPer_;

    omnetpp::simsignal_t voIPFrameLossSignal_;
    omnetpp::simsignal_t voIPFrameDelaySignal_;
    omnetpp::simsignal_t voIPPlayoutDelaySignal_;
    omnetpp::simsignal_t voIPMosSignal_;
    omnetpp::simsignal_t voIPTaildropLossSignal_;
    omnetpp::simsignal_t voIPPlayoutLossSignal_;
    omnetpp::simsignal_t voIPJitterSignal_;
    omnetpp::simsignal_t voIPReceivedThroughput_;

    virtual void finish() override;

  protected:

    std::string basePath =
            "/home/mason/Research/Project_MultiRAT_TS_USRA/simu5G/simulations/NR/MultiRATHO_v5/results/";
    std::ofstream avgFile;
    std::ofstream latencyDebugFile;

    virtual int numInitStages() const override { return inet::NUM_INIT_STAGES; }
    void initialize(int stage) override;
    void handleMessage(omnetpp::cMessage *msg) override;
    double eModel(omnetpp::simtime_t delay, double loss);
    void playout(bool finish);
    void performanceAnalysis_VoIPReceiver();
    enum SpeedCategory {
        SPEED_020,      // 0-20 km/h
        SPEED_2140,     // 21-40 km/h
        SPEED_4160,     // 41-60 km/h
        SPEED_6180,     // 61-80 km/h
        SPEED_81100,    // 81-100 km/h
        SPEED_101120,   // 101-120 km/h
        SPEED_121140,   // 121-140 km/h
        SPEED_141160,   // 141-160 km/h
        SPEED_160PLUS,  // 160+ km/h
        SPEED_COUNT     // Number of speed categories
    };
    SpeedCategory categorizeSpeed(double vSpeed);
    void determineSpeedCategory();
    double global_tputSample = 0, avg_global_tputSample = 0;
    double global_pLossRatio = 0, avg_global_pLossRatio = 0;
    double global_latency = 0, avg_global_latency = 0;

    inet::simtime_t lastTputTime_;
    long long lastTputBytes_;


    std::string filePath_VoIPReceiver = "/home/mason/Research/Project_MultiRAT_TS_Original/simu5G/src/DataFiles/";

    QoSManager* qosManager = nullptr;

  public:
    QoSManager* getQoSManager() const { return qosManager; }
};

#endif

