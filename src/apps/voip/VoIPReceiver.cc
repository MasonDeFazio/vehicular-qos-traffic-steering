//
//                  Simu5G
//
// Authors: Giovanni Nardini, Giovanni Stea, Antonio Virdis (University of Pisa)
//
// This file is part of a software released under the license included in file
// "license.pdf". Please read LICENSE and README files before using it.
// The above files and the present reference are part of the software itself,
// and cannot be removed from it.mPlayoutDelay_
//
#include "stack/ip2nic/QoSManager.h"

#include "apps/voip/VoIPReceiver.h"
#include <fstream>
#include <iostream>
#include <vector>
#include <iomanip>
#include <numeric>

bool isPerformedAnalysisVoIPReceiver = false;
std::vector<double> throughputV;
std::vector<double> plrV;
std::vector<double> latencyV;
std::vector<double> vehicleSpeeds;
double vSpeed = 0;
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
// Store counts for each category
std::vector<long long> speedCategoryCounts(SPEED_COUNT, 0);

std::vector<double> throughputSumPerCategory(SPEED_COUNT, 0.0);
std::vector<double> plrSumPerCategory(SPEED_COUNT, 0.0);
std::vector<double> plrSumPerToS(8, 0.0);
std::vector<double> latencySumPerCategory(SPEED_COUNT, 0.0);
std::vector<double> latencySumPerToS(8, 0.0);
std::vector<double> proportionalLossSumPerCategory(SPEED_COUNT, 0.0);

std::vector<long long> throughputCountPerCategory(SPEED_COUNT, 0);
std::vector<long long> plrCountPerCategory(SPEED_COUNT, 0);
std::vector<long long> plrCountPerToS(8, 0);
std::vector<long long> latencyCountPerCategory(SPEED_COUNT, 0);
std::vector<long long> latencyCountPerToS(8, 0);
std::vector<long long> proportionalLossCountPerCategory(SPEED_COUNT, 0);


std::vector<double> tputBytesPerToS(8, 0.0);
std::vector<double> tputPerToS(8, 0.0);

std::vector<inet::simtime_t> lastTputTimePerToS(8, SIMTIME_ZERO);
std::vector<long long> lastTputBytesPerToS(8, 0);

std::vector<long long> tputCountPerToS(8, 0);
std::vector<long long> totalBytesPerToS(8, 0);




Define_Module(VoIPReceiver);

using namespace std;
using namespace inet;

VoIPReceiver::~VoIPReceiver()
{
    if (latencyDebugFile.is_open())
        latencyDebugFile.close();


    while (!mPlayoutQueue_.empty())
    {
        delete mPlayoutQueue_.front();
        mPlayoutQueue_.pop_front();
    }

    while (!mPacketsList_.empty())
    {
        delete mPacketsList_.front();
        mPacketsList_.pop_front();
    }


}

static int initializedRunNumber = -1;

static void resetVoipGlobalStatistics()
{
    isPerformedAnalysisVoIPReceiver = false;

    std::fill(throughputV.begin(), throughputV.end(), 0.0);
    std::fill(plrV.begin(), plrV.end(), 0.0);
    std::fill(latencyV.begin(), latencyV.end(), 0.0);
    std::fill(vehicleSpeeds.begin(), vehicleSpeeds.end(), 0.0);

    std::fill(speedCategoryCounts.begin(),
              speedCategoryCounts.end(), 0);

    std::fill(throughputSumPerCategory.begin(),
              throughputSumPerCategory.end(), 0.0);

    std::fill(plrSumPerCategory.begin(),
              plrSumPerCategory.end(), 0.0);

    std::fill(latencySumPerCategory.begin(),
              latencySumPerCategory.end(), 0.0);

    std::fill(proportionalLossSumPerCategory.begin(),
              proportionalLossSumPerCategory.end(), 0.0);

    std::fill(throughputCountPerCategory.begin(),
              throughputCountPerCategory.end(), 0);

    std::fill(plrCountPerCategory.begin(),
              plrCountPerCategory.end(), 0);

    std::fill(latencyCountPerCategory.begin(),
              latencyCountPerCategory.end(), 0);

    std::fill(proportionalLossCountPerCategory.begin(),
              proportionalLossCountPerCategory.end(), 0);

    std::fill(plrSumPerToS.begin(),
              plrSumPerToS.end(), 0.0);

    std::fill(plrCountPerToS.begin(),
              plrCountPerToS.end(), 0);

    std::fill(latencySumPerToS.begin(),
              latencySumPerToS.end(), 0.0);

    std::fill(latencyCountPerToS.begin(),
              latencyCountPerToS.end(), 0);

    std::fill(tputBytesPerToS.begin(),
              tputBytesPerToS.end(), 0.0);

    std::fill(tputPerToS.begin(),
              tputPerToS.end(), 0.0);

    std::fill(tputCountPerToS.begin(),
              tputCountPerToS.end(), 0);

    std::fill(totalBytesPerToS.begin(),
              totalBytesPerToS.end(), 0);

    std::fill(lastTputTimePerToS.begin(),
              lastTputTimePerToS.end(), SIMTIME_ZERO);

    std::fill(lastTputBytesPerToS.begin(),
              lastTputBytesPerToS.end(), 0);
}

void VoIPReceiver::handleMessage(cMessage *msg)
{
    if (msg->isSelfMessage())
        return;
    Packet* pPacket = check_and_cast<Packet*>(msg);

    if (pPacket == 0)
    {
        throw cRuntimeError("VoIPReceiver::handleMessage - FATAL! Error when casting to inet packet");
    }

    // read VoIP header
    auto voipHeader = pPacket->popAtFront<VoipPacket>();

    //extract Type of service from voip header
    int tos = voipHeader->getQosClass();
    int ueId = voipHeader->getUeId();


    //QoS manager
    //DONT USE qosManager->onPacketReceived(ueId, 1.0);



    // PER-ToS THROUGHPUT
    // --------------------------------------------------
    int bytes = B(voipHeader->getChunkLength()).get();

    if (tos >= 0 && tos < 8) {
        totalBytesPerToS[tos] += bytes;
    }

    if (mInit_)
    {
        mCurrentTalkspurt_ = voipHeader->getIDtalk();
        mInit_ = false;
    }

    if (mCurrentTalkspurt_ != voipHeader->getIDtalk())
    {
        playout(false);
        mCurrentTalkspurt_ = voipHeader->getIDtalk();
    }

    EV << "VoIPReceiver::handleMessage - Packet received: TALK[" << voipHeader->getIDtalk() << "] - FRAME[" << voipHeader->getIDframe() << " size: " << voipHeader->getChunkLength() << " bytes]\n";

    //calculating throughput
    // emit throughput sample
    totalRcvdBytes_ += (int)B(voipHeader->getChunkLength()).get();

    simtime_t now = simTime();
    double dt = SIMTIME_DBL(now - lastTputTime_);
    long long bytesSince = totalRcvdBytes_ - lastTputBytes_;

    if (dt > 0.0) {
        global_tputSample = bytesSince / dt;  // bytes/sec
        lastTputTime_ = now;
        lastTputBytes_ = totalRcvdBytes_;
    }
    avg_global_tputSample = (avg_global_tputSample + global_tputSample) / 2;


//    std::cout << "Throughput (VoIPReceiver - Inside): " << global_tputSample << endl;
//    std::cout << "Throughput (VoIPReceiver - Avg Inside): " << avg_global_tputSample << endl;

    //writing throughput to file
    //std::ofstream tputOutFile(filePath_VoIPReceiver + "throughput.txt");
    //tputOutFile << global_tputSample << endl;
    //tputOutFile.close();

    //calculating performance analysis for Speed Category
    determineSpeedCategory();

    auto packetToBeQueued = voipHeader->dup();
    packetToBeQueued->setArrivalTime(simTime());
    mPacketsList_.push_back(packetToBeQueued);

    delete pPacket;
}

void VoIPReceiver::determineSpeedCategory()
{
    double speedDouble = 0;
    //std::ifstream file(filePath_VoIPReceiver + "speedFile.txt");
    //if (file.is_open()) {
    //    file >> speedDouble;
    //    file.close();
    //}

    double vSpeed = speedDouble * 3.6; // m/s → km/h
    SpeedCategory category = categorizeSpeed(vSpeed);

    speedCategoryCounts[category]++;

    // Throughput
    throughputSumPerCategory[category] += global_tputSample;
    throughputCountPerCategory[category]++;

    // Packet loss ratio (fraction, not %)
    plrSumPerCategory[category] += global_pLossRatio;
    plrCountPerCategory[category]++;

    // One-way latency
    latencySumPerCategory[category] += global_latency;
    latencyCountPerCategory[category]++;
}

void VoIPReceiver::initialize(int stage)
{
    if (stage != inet::INITSTAGE_APPLICATION_LAYER)
        return;

    //QoS Manager

    if (stage != inet::INITSTAGE_APPLICATION_LAYER)
        return;

    int activeRunNumber =
        getEnvir()->getConfigEx()->getActiveRunNumber();

    if (initializedRunNumber != activeRunNumber)
    {
        resetVoipGlobalStatistics();
        initializedRunNumber = activeRunNumber;

        EV_INFO << "[VoIPReceiver] Reset global statistics for run "
                << activeRunNumber << "\n";
    }

    //output file
    std::string algorithmType = par("networkType").stdstringValue();
    std::string seed = inet::getEnvir()->getConfig()->getConfigValue("seed-set");
    std::string rep = inet::getEnvir()->getConfigEx()->getVariable("repetition");
    std::string map = par("mapName").stdstringValue();


    avgFile.open(
        basePath + map + "/" +
        algorithmType + "/" +
        seed + "/" +
        algorithmType + "_avg_metrics_" +
        seed + "_" + rep + ".csv",
        std::ios::out | std::ios::trunc
    );

    if (!avgFile.is_open())
    {
        throw cRuntimeError(
            "Could not open avg metrics file for repetition %s",
            rep.c_str()
        );
    }

    avgFile << "tos,avgLat,avgPlr,avgThru\n";

    //latencyDebugFile.open(basePath + map + "/" + algorithmType + "/" + seed + "/" + algorithmType + "_latency_debug_" + seed + "_" + rep +  ".csv");

/*    latencyDebugFile
        << "processingTime,"
        << "arrivalTime,"
        << "payloadTime,"
        << "latency,"
        << "ueId,"
        << "tos,"
        << "talkId,"
        << "frameId,"
        << "receiverModule\n";*/

    const char *qosPath = par("qosManager").stringValue();

    qosManager = nullptr;

    if (qosPath != nullptr && qosPath[0] != '\0') {
        qosManager = getModuleFromPar<QoSManager>(par("qosManager"), this);
    }

    if (!qosManager) {
        EV << "VoIPReceiver: no QoSManager, continuing without QoS\n";
    }
    // Qos Manager End

    emodel_Ie_ = par("emodel_Ie_");
    emodel_Bpl_ = par("emodel_Bpl_");
    emodel_A_ = par("emodel_A_");
    emodel_Ro_ = par("emodel_Ro_");

    mBufferSpace_ = par("dim_buffer");
    mSamplingDelta_ = par("sampling_time");
    mPlayoutDelay_ = par("playout_delay");

    mInit_ = true;

    int port = par("localPort");
    EV << "VoIPReceiver::initialize - binding to port: local:" << port << endl;
    if (port != -1)
    {
        socket.setOutputGate(gate("socketOut"));
        socket.bind(port);
    }

    totalRcvdBytes_ = 0;
    warmUpPer_ = getSimulation()->getWarmupPeriod();

    voIPFrameLossSignal_ = registerSignal("voIPFrameLoss");
    voIPFrameDelaySignal_ = registerSignal("voIPFrameDelay");
    voIPPlayoutDelaySignal_ = registerSignal("voIPPlayoutDelay");
    voIPMosSignal_ = registerSignal("voIPMos");
    voIPTaildropLossSignal_ = registerSignal("voIPTaildropLoss");
    voIPJitterSignal_ = registerSignal("voIPJitter");
    voIPPlayoutLossSignal_ = registerSignal("voIPPlayoutLoss");
    voIPReceivedThroughput_ = registerSignal("voIPReceivedThroughput");

    lastTputTime_ = simTime();
    lastTputBytes_ = 0;

}




void VoIPReceiver::playout(bool finish)
{
    if (mPacketsList_.empty())
        return;

    double sample;

    VoipPacket* pPacket = mPacketsList_.front();



    // ToS used for the overall playout-loss calculation after the loop
    int batchTos = pPacket->getQosClass();







    simtime_t firstPlayoutTime = pPacket->getArrivalTime() + mPlayoutDelay_;
    unsigned int n_frames = pPacket->getNframes();
    unsigned int playoutLoss = 0;
    unsigned int tailDropLoss = 0;
    unsigned int channelLoss;



    if (finish)
    {
        PacketsList::iterator it;
        unsigned int maxId = 0;
        for (it = mPacketsList_.begin(); it != mPacketsList_.end(); it++)
            maxId = std::max(maxId, (*it)->getIDframe());
        channelLoss = maxId + 1 - mPacketsList_.size();
    }

    else
        channelLoss = pPacket->getNframes() - mPacketsList_.size();

    sample = ((double) channelLoss / (double) n_frames);
    emit(voIPFrameLossSignal_, sample);

    //Vector for managing duplicates
    std::vector<bool> isArrived;
    isArrived.resize(n_frames, false);

    simtime_t last_jitter = 0.0;
    simtime_t max_jitter = -1000.0;

    while (!mPacketsList_.empty())
    {



        pPacket = mPacketsList_.front();


        int tos = pPacket->getQosClass();
        int ueId = pPacket->getUeId();

/*        double oneWayDelay =
            SIMTIME_DBL(pPacket->getArrivalTime() - pPacket->getPayloadTimestamp());

        long long id = (long long)(pPacket->getPayloadTimestamp().dbl() * 1e9);*/

        double processingTime = SIMTIME_DBL(simTime());
        double arrivalTime = SIMTIME_DBL(pPacket->getArrivalTime());
        double payloadTime = SIMTIME_DBL(pPacket->getPayloadTimestamp());

        double oneWayDelay = arrivalTime - payloadTime;

        long long id =
            static_cast<long long>(payloadTime * 1e9);

        if (oneWayDelay > 1.0)
        {
            latencyDebugFile
                << processingTime << ","
                << arrivalTime << ","
                << payloadTime << ","
                << oneWayDelay << ","
                << ueId << ","
                << tos << ","
                << pPacket->getIDtalk() << ","
                << pPacket->getIDframe() << ","
                << getFullPath()
                << "\n";
        }


        //std::cout << "ueId " << ueId << endl;

        // ---------------- QoSManager update ----------------
        QoSManager *qos =
            getModuleFromPar<QoSManager>(par("qosManager"), this);


        if (qos && ueId >= 0) {
            //std::cout << "Added Latency to " << ueId << endl;
            qos->onPacketReceived(ueId, tos, oneWayDelay, id );
        }



        global_latency = oneWayDelay;





        avg_global_latency = (avg_global_latency + global_latency) / 2;


        //get latencies per ToS
        if (tos >= 0 && tos < 8) {
            latencySumPerToS[tos] += oneWayDelay;
            latencyCountPerToS[tos]++;
            //std::cout << "[VoIP Receiver]: Type of service = " << tos << " Sum="<<latencySumPerToS[tos] <<" Count="<<latencyCountPerToS[tos] << endl;
        }

        sample = SIMTIME_DBL(pPacket->getArrivalTime() - pPacket->getPayloadTimestamp());
        emit(voIPFrameDelaySignal_, sample);

        unsigned int IDframe = pPacket->getIDframe();

        pPacket->setPlayoutTime(firstPlayoutTime + IDframe * mSamplingDelta_);

        last_jitter = pPacket->getArrivalTime() - pPacket->getPlayoutTime();
        max_jitter = std::max(max_jitter, last_jitter);

        // avoid printing during finish (as it will print to the standard output)
        if(!finish)
        {
            EV << "VoIPReceiver::playout - Jitter measured: " << last_jitter << " TALK[" << pPacket->getIDtalk() << "] - FRAME[" << IDframe << "]\n";
        }

        if (IDframe < n_frames)
        {
            //Duplicates management
            if (isArrived[IDframe])
            {
                // avoid printing during finish (as it will print to the standard output)
                if(!finish)
                    EV << "VoIPReceiver::playout - Duplicated Packet: TALK[" << pPacket->getIDtalk() << "] - FRAME[" << IDframe << "]\n";
                delete pPacket;
            }
            else if( last_jitter > 0.0 )
            {
                ++playoutLoss;
                // avoid printing during finish (as it will print to the standard output)
                if(!finish)
                    EV << "VoIPReceiver::playout - out of time packet deleted: TALK[" << pPacket->getIDtalk() << "] - FRAME[" << IDframe << "]\n";
                emit(voIPJitterSignal_, last_jitter);
                delete pPacket;
            }
            else
            {
                while( !mPlayoutQueue_.empty() && pPacket->getArrivalTime() > mPlayoutQueue_.front()->getPlayoutTime() )
                {
                    ++mBufferSpace_;
                    delete mPlayoutQueue_.front();
                    mPlayoutQueue_.pop_front();
                }

                if(mBufferSpace_ > 0)
                {
                    // avoid printing during finish (as it will print to the standard output)
                    if(!finish)
                    {
                        EV << "VoIPReceiver::playout - Sampleable packet inserted into buffer: TALK["<< pPacket->getIDtalk() << "] - FRAME[" << IDframe
                           << "] - arrival time[" << pPacket->getArrivalTime() << "] -  sampling time[" << pPacket->getPlayoutTime() << "]\n";
                    }
                    --mBufferSpace_;

                    //duplicates management
                    isArrived[IDframe] = true;

                    mPlayoutQueue_.push_back(pPacket);
                }
                else
                {
                    ++tailDropLoss;
                    // avoid printing during finish (as it will print to the standard output)
                    if(!finish)
                    {
                        EV << "VoIPReceiver::playout - Buffer is full, discarding packet: TALK[" << pPacket->getIDtalk() << "] - FRAME["
                           << IDframe << "] - arrival time[" << pPacket->getArrivalTime() << "]\n";
                    }
                    delete pPacket;
                }
            }
        }

        mPacketsList_.pop_front();
    }

    //calculating packet loss ratio
    global_pLossRatio =
        (n_frames > 0) ? ((double)playoutLoss / (double)n_frames) : 0.0;


    // ---- PLR per ToS (fraction, not %) ----
    if (batchTos >= 0 && batchTos < 8) {
        plrSumPerToS[batchTos] += global_pLossRatio;
        plrCountPerToS[batchTos]++;
    }

    avg_global_pLossRatio = (avg_global_pLossRatio + global_pLossRatio) / 2;
//    std::cout << "VoIPReceiver: Packet Loss Ratio (VoIPReceiver - Inside): " << global_pLossRatio << endl;
//    std::cout << "VoIPReceiver: Packet Loss Ratio (VoIPReceiver - Avg Inside): " << avg_global_pLossRatio << endl;

    double proportionalLoss = ((double)tailDropLoss + (double)playoutLoss + (double)channelLoss) / (double)n_frames;

    // avoid printing during finish (as it will print to the standard output)
    if(!finish)
    {
        EV << "VoIPReceiver::playout - proportionalLoss " << proportionalLoss << "(tailDropLoss=" << tailDropLoss << " - playoutLoss="
           <<  playoutLoss << " - channelLoss=" << channelLoss << ")\n\n";
    }

    double mos = eModel(mPlayoutDelay_, proportionalLoss);
    emit(voIPPlayoutDelaySignal_, mPlayoutDelay_);

    sample = ((double) playoutLoss / (double) n_frames);
    emit(voIPPlayoutLossSignal_, sample);

    sample = mos;
    emit(voIPMosSignal_, sample);

    sample = ((double) tailDropLoss / (double) n_frames);
    emit(voIPTaildropLossSignal_, sample);

    // avoid printing during finish (as it will print to the standard output)
    if(!finish)
    {
        EV << "VoIPReceiver::playout - Computed MOS: eModel( " << mPlayoutDelay_ << " , " << tailDropLoss << "+" << playoutLoss << "+"
           << channelLoss << " ) = " << mos << "\n";
    }

    mPlayoutDelay_ += max_jitter;
    if (mPlayoutDelay_ < 0.0)
        mPlayoutDelay_ = 0.0;
    // avoid printing during finish (as it will print to the standard output)
    if(!finish)
        EV << "\t New Playout Delay: " << mPlayoutDelay_ << "\n\n";
}

double VoIPReceiver::eModel(simtime_t delay, double loss)
{
    double delayms = 1000 * SIMTIME_DBL(delay);;

    // Compute the Id parameter
    int u = ((delayms - 177.3) > 0 ? 1 : 0);
    double id = 0.0;
    id = 0.024 * delayms + 0.11 * (delayms - 177.3) * u;

    // Compute packet loss in %
    double p = loss * 100;

    // Compute the Ie,eff parameter
    double ie_eff = emodel_Ie_ + (95 - emodel_Ie_) * p / (p + emodel_Bpl_);

    // Compute the R factor
    double Rfactor = emodel_Ro_ - id - ie_eff + emodel_A_;

    // Compute the MOS value
    double mos = 0.0;

    if (Rfactor < 0)
    {
        mos = 1.0;
    }
    else if (Rfactor > 100)
    {
        mos = 4.5;
    }
    else
    {
        mos = 1 + 0.035 * Rfactor + 7 * pow(10, (double) -6) * Rfactor *
            (Rfactor - 60) * (100 - Rfactor);
    }

    mos = (mos < 1) ? 1 : mos;

    return mos;
}

// Categorize a vehicle's speed
VoIPReceiver::SpeedCategory VoIPReceiver::categorizeSpeed(double vSpeed) {
    if (vSpeed <= 20) {
        return SPEED_020;
    } else if (vSpeed <= 40) {
        return SPEED_2140;
    } else if (vSpeed <= 60) {
        return SPEED_4160;
    } else if (vSpeed <= 80) {
        return SPEED_6180;
    } else if (vSpeed <= 100) {
        return SPEED_81100;
    } else if (vSpeed <= 120) {
        return SPEED_101120;
    } else if (vSpeed <= 140) {
        return SPEED_121140;
    } else if (vSpeed <= 160) {
        return SPEED_141160;
    } else {
        return SPEED_160PLUS;
    }
}

void VoIPReceiver::performanceAnalysis_VoIPReceiver()
{
    if (simTime().dbl() > 100 && !isPerformedAnalysisVoIPReceiver)
    {
        isPerformedAnalysisVoIPReceiver = true; // to print one time

        double simDuration = simTime().dbl();  // seconds

        std::cout << "---------------------------------------------------------------" << endl;
        std::cout << "End Simtime (VoIPReceiver) - " << simTime().dbl() << endl;

        // Output the counts and calculate the running average for each Speed Category
        for (int i = 0; i < SPEED_COUNT; i++)
        {
            // Calculate average throughput, packet loss ratio, latency, and proportional loss
            double avgThroughput = (throughputCountPerCategory[i] > 0) ? throughputSumPerCategory[i] / throughputCountPerCategory[i] : 0.0;
            double avgPLR = (plrCountPerCategory[i] > 0) ? plrSumPerCategory[i] / plrCountPerCategory[i] : 0.0;
            double avgLatency = (latencyCountPerCategory[i] > 0) ? latencySumPerCategory[i] / latencyCountPerCategory[i] : 0.0;
            double avgProportionalLoss = (proportionalLossCountPerCategory[i] > 0) ? proportionalLossSumPerCategory[i] / proportionalLossCountPerCategory[i] : 0.0;

            double avgPLRPercent = avgPLR * 100.0;


            std::cout << "Speed Category " << i << " Count: " << speedCategoryCounts[i] << std::endl;
            std::cout << "Speed Category " << i << " Average Throughput : " << avgThroughput << std::endl;
            std::cout << "Speed Category " << i << " Throughput: " << throughputSumPerCategory[i] << std::endl;
            std::cout << "Speed Category " << i << " Average Packet Loss Ratio (%): " << avgPLRPercent << std::endl;
            std::cout << "Speed Category " << i << " Average Latency: " << avgLatency << std::endl;
            std::cout << "Speed Category " << i << " Latency: " << latencySumPerCategory[i] << std::endl;
            std::cout << "Speed Category " << i << " Average Proportional Loss: " << avgProportionalLoss << std::endl;
            std::cout << "Speed Category " << i << " Proportional Loss: " << proportionalLossSumPerCategory[i] << std::endl;
        }
        // ---------------------------------------------------------------
        // Per-ToS latency analysis
        // ---------------------------------------------------------------
        std::cout << "\nPer-ToS Average Latency\n";



        for (int tos = 0; tos < 8; tos++)
        {

            double avgLatencyToS = 0.0;
            double avgPlrToS = 0.0;
            double avgTputToS = 0.0;

            //LATENCY
            if (latencyCountPerToS[tos] > 0)
            {
                avgLatencyToS = latencySumPerToS[tos] / latencyCountPerToS[tos];

                std::cout << "ToS " << tos
                          << " Average Latency: "
                          << avgLatencyToS << " s"
                          << " (samples=" << latencyCountPerToS[tos] << ")\n";
            }
            else
            {
                std::cout << "ToS " << tos
                          << " Average Latency: N/A (no packets)\n";
            }

            //PLR
            if (plrCountPerToS[tos] > 0)
            {
                avgPlrToS = plrSumPerToS[tos] / plrCountPerToS[tos];

                std::cout << "ToS " << tos
                          << " Average PLR: "
                          << avgPlrToS * 100.0 << " %"
                          << " (samples=" << plrCountPerToS[tos] << ")\n";
            }
            else
            {
                std::cout << "ToS " << tos
                          << " Average PLR: N/A (no packets)\n";
            }
            //THRUPUT
            if (totalBytesPerToS[tos] > 0) {
                avgTputToS = (totalBytesPerToS[tos] * 8.0) / simDuration / 1e6;

                std::cout << "ToS " << tos
                          << " Average Throughput: "
                          << avgTputToS << " Mb/s\n";
            } else {
                std::cout << "ToS " << tos
                          << " Average Throughput: N/A (no packets)\n";
            }

            avgFile << tos << ","
                    << avgLatencyToS << ","
                    << avgPlrToS * 100.0 << ","
                    << avgTputToS << "\n";
        }

        std::cout << "---------------------------------------------------------------" << endl;




        // --------------------------------------------------
        // Open per-run output file (OMNeT++ result directory)
        // --------------------------------------------------
        //std::string fname =
          //  std::string(getEnvir()->getConfigEx()->getVariable("resultdir")) +
            //"/voip_per_tos_run_" +
            //std::to_string(getEnvir()->getConfigEx()->getActiveRunNumber()) +
            //".txt";

        std::string fname =
            std::string(getEnvir()->getConfigEx()->getVariable("resultdir")) +
            "/voip_per_tos_run_" +
            std::to_string(getEnvir()->getConfigEx()->getActiveRunNumber()) +
            "_rep_" +
            std::string(getEnvir()->getConfigEx()->getVariable("repetition")) +
            ".txt";




        std::ofstream out(fname);
        out << std::fixed << std::setprecision(6);

        out << "---------------------------------------------------------------\n";
        out << "End Simtime (VoIPReceiver): " << simTime().dbl() << " s\n";
        out << "Repeat index: " << "\n";
        out << "---------------------------------------------------------------\n";


        // --------------------------------------------------
        // Per-ToS latency / PLR / throughput
        // --------------------------------------------------
        out << "\nPer-ToS Performance Metrics\n";

        for (int tos = 0; tos < 8; tos++)
        {
            out << "\nToS " << tos << "\n";

            // ---------- LATENCY ----------
            if (latencyCountPerToS[tos] > 0) {
                double avgLatency =
                    latencySumPerToS[tos] / latencyCountPerToS[tos];

                out << "  Avg Latency: "
                    << avgLatency << " s "
                    << "(samples=" << latencyCountPerToS[tos] << ")\n";
            } else {
                out << "  Avg Latency: N/A (no packets)\n";
            }

            // ---------- PLR ----------
            if (plrCountPerToS[tos] > 0) {
                double avgPLR =
                    plrSumPerToS[tos] / plrCountPerToS[tos];

                out << "  Avg PLR: "
                    << avgPLR * 100.0 << " % "
                    << "(samples=" << plrCountPerToS[tos] << ")\n";
            } else {
                out << "  Avg PLR: N/A (no packets)\n";
            }

            // ---------- THROUGHPUT ----------
            if (totalBytesPerToS[tos] > 0) {
                double avgThroughput =
                    (totalBytesPerToS[tos] * 8.0) / simDuration / 1e6;

                out << "  Avg Throughput: "
                    << avgThroughput << " Mb/s\n";
            } else {
                out << "  Avg Throughput: N/A (no packets)\n";
            }
        }

        out << "---------------------------------------------------------------\n";
        out.close();
    }
}

void VoIPReceiver::finish()
{
    // Process the final queued talkspurt first
    playout(true);

    // Then calculate and write averages
    performanceAnalysis_VoIPReceiver();

    if (avgFile.is_open())
    {
        avgFile.flush();
        avgFile.close();
    }

    if (latencyDebugFile.is_open())
    {
        latencyDebugFile.flush();
        latencyDebugFile.close();
    }
}

