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

#ifndef _LTE_AIRPHYUE_H_
#define _LTE_AIRPHYUE_H_

#include "stack/phy/layer/LtePhyBase.h"
#include "stack/phy/das/DasFilter.h"
#include "stack/mac/layer/LteMacUe.h"
#include "stack/rlc/um/LteRlcUm.h"
#include "stack/pdcp_rrc/layer/LtePdcpRrc.h"
#include <stack/phy/layer/calParameter.h>
#include "stack/ip2nic/AcSarsaRL.h"   // or whatever header defines AcSarsaRL


class DasFilter;

class LtePhyUe : public LtePhyBase
{
  protected:
    /** Master MacNodeId */
    MacNodeId masterId_;

    /** Statistic for serving cell */
    omnetpp::simsignal_t servingCell_;

    /** Self message to trigger handover procedure evaluation */
    omnetpp::cMessage *handoverStarter_;

    /** Self message to start the handover procedure */
    omnetpp::cMessage *handoverTrigger_;

    /** RSSI received from the current serving node */
    double currentMasterRssi_;

    /** ID of not-master node from wich highest RSSI was received */
    MacNodeId candidateMasterId_;

    /** Highest RSSI received from not-master node */
    double candidateMasterRssi_;

    /**
     * Hysteresis threshold to evaluate handover: it introduces a small polarization to
     * avoid multiple subsequent handovers
     */
    double hysteresisTh_;

    /**
     * Value used to divide currentMasterRssi_ and create an hysteresisTh_
     * Use zero to have hysteresisTh_ == 0.
     */
    // TODO: bring it to ned par!
    double hysteresisFactor_;

    /**
     * Time interval elapsing from the reception of first handover broadcast message
     * to the beginning of handover procedure.
     * It must be a small number greater than 0 to ensure that all broadcast messages
     * are received before evaluating handover.
     * Note that broadcast messages for handover are always received at the very same time
     * (at bdcUpdateInterval_ seconds intervals).
     */
    // TODO: bring it to ned par!
    double handoverDelta_;

    // time for completion of the handover procedure
    double handoverLatency_;
    double handoverDetachment_;
    double handoverAttachment_;

    // lower threshold of RSSI for detachment
    double minRssi_;

    /**
     * Handover switch
     */
    bool enableHandover_;

    /**
     * Pointer to the DAS Filter: used to call das function
     * when receiving broadcasts and to retrieve physical
     * antenna properties on packet reception
     */
    DasFilter* das_;

    /// Threshold for antenna association
    // TODO: bring it to ned par!
    double dasRssiThreshold_;

    /** set to false if a battery is not present in module or must have infinite capacity */
    bool useBattery_;
    double txAmount_;    // drawn current amount for tx operations (mA)
    double rxAmount_;    // drawn current amount for rx operations (mA)

    LteMacUe *mac_;
    LteRlcUm *rlcUm_;
    LtePdcpRrcBase *pdcp_;

    omnetpp::simtime_t lastFeedback_;

    // support to print averageCqi at the end of the simulation
    std::vector<short int> cqiDlSamples_;
    std::vector<short int> cqiUlSamples_;
    unsigned int cqiDlSum_;
    unsigned int cqiUlSum_;
    unsigned int cqiDlCount_;
    unsigned int cqiUlCount_;


    virtual void initialize(int stage) override;
    virtual void handleSelfMessage(omnetpp::cMessage *msg) override;
    virtual void handleAirFrame(omnetpp::cMessage* msg) override;
    virtual void finish() override;
    virtual void finish(cComponent *component, omnetpp::simsignal_t signalID) override {cIListener::finish(component, signalID);}

    virtual void handleUpperMessage(omnetpp::cMessage* msg) override;


    /**
     * Utility function to update the hysteresis threshold using hysteresisFactor_.
     */
    double updateHysteresisTh(double v);

    void handoverHandler(LteAirFrame* frame, UserControlInfo* lteInfo);

    void deleteOldBuffers(MacNodeId masterId);

    virtual void triggerHandover();
    virtual void doHandover();
    AcSarsaRL acSarsaRl_;


  public:


    struct TSMDDecision
    {
        int networkType = 0;
        double reward = 0.0;
    };

    TSMDDecision getTSMDDecision(
        MacNodeId ueId,
        int tos
    );

    LtePhyUe();
    virtual ~LtePhyUe();
    DasFilter *getDasFilter();
    /**
     * Send Feedback, called by feedback generator in DL
     */
    virtual void sendFeedback(LteFeedbackDoubleVector fbDl, LteFeedbackDoubleVector fbUl, FeedbackRequest req);
    MacNodeId getMasterId() const
    {
        return masterId_;
    }
    omnetpp::simtime_t coherenceTime(double speed)
    {
        double fd = (speed / SPEED_OF_LIGHT) * carrierFrequency_;
        return 0.1 / fd;
    }

    void recordCqi(unsigned int sample, Direction dir);
    double getAverageCqi(Direction dir);
    double getVarianceCqi(Direction dir);

    std::string filePath_ltePhyUe =
        "/home/mason/Research/Project_MultiRAT_TS_USRA/simu5G/src/DataFiles/";
    MacNodeId combinedNodeId_LtePhyUe = 0;
    double rssi_cur = 1, rssi_past = 1, rssi_hys = 1, rssi_beta = 1;
    double sinr_cur = 1, sinr_past = 1, sinr_hys = 1, sinr_beta = 1;
    double rsrp_cur = 1, rsrp_past = 1, rsrp_hys = 1, rsrp_beta = 1;
    double rsrq_cur = 1;
    double towerload_cur = 0.01, towerload_past = 0.01, towerload_hys = 0.01, towerload_beta = 0.01;
    double dist_cur = 100, dist_past = 100, dist_hys = 100, dist_beta = 100, dist_min = 100;
    double q_val = 1, q_ratSel = 1, q_srv = 1, q_mbr = 1, q_reward = 1;
    double q_alpha = 0.01, q_gamma = 0.01;
    int tsDecision = 10;
    int lastDecisionTime = -999999;
    std::vector<double> rssi_betaV, sinr_betaV, rsrp_betaV, dist_betaV, towerload_betaV;
    int prevRAT = 0, curRAT = 1, chgRATSimTime = 0;
    double UESpeed = 1;
    std::vector<double> UESpeedV;
    int predCoordX = 0, predCoordY = 0, locationTime = 0;
    double minDistance = 0;
    MacNodeId predClosestTower = 5;
    int resultScore = 0;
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

    void storePerformanceAnalysisLtePhyUe();
    void performanceAnalysisDensityLtePhyUe();
    void clearTxtFile(std::string filename);
    MacNodeId combinedNodeIdFun_LtePhyUe(MacNodeId nodeId_);
    void readFileNodeTowerDistance(const std::string& filename);
    double findMinDistance(MacNodeId combinedVehicleId);
    double normalizeZScore(const std::vector<double>& values, double new_q_val);
    double getNodeSpeed();
    void updateAlphaGamma(double avgUESpeed);
    std::pair<double, MacNodeId> getMaxNormQVal(MacNodeId combinedNodeId_LtePhyUe);
    void getDirUEFromFile(const std::string& filePath);
    double calculateDistance(const std::tuple<int, int>& towerCoord, const std::tuple<int, int>& nodeCoord);
    double isDifferenceLessThan15Percent(double value1, double value2);
    void performanceAnalysisSpeedLtePhyUe();
    SpeedCategoryLtePhyUe categorizeSpeedLtePhyUe(double vSpeedLtePhyUe);
    void determineSpeedCatMetLtePhyUe(int metricType);
    void writeTowerNodeConnFile(const std::string& filename, MacNodeId towerId, MacNodeId nodeId);
    int getTowerDegree(int towerId);
    double getTowerLoadRatio(int towerId);
};

#endif  /* _LTE_AIRPHYUE_H_ */
