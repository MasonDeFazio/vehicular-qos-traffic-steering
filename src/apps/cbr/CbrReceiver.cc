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

#include "CbrReceiver.h"

Define_Module(CbrReceiver);
using namespace inet;

simtime_t rcvTime;
double total_lossRate = 0, count_total_lossRate = 0;

simsignal_t CbrReceiver::cbrFrameLossSignal_ = registerSignal("cbrFrameLossSignal");
simsignal_t CbrReceiver::cbrFrameDelaySignal_ = registerSignal("cbrFrameDelaySignal");
simsignal_t CbrReceiver::cbrJitterSignal_ = registerSignal("cbrJitterSignal");
simsignal_t CbrReceiver::cbrReceivedThroughtput_ = registerSignal("cbrReceivedThroughtputSignal");
simsignal_t CbrReceiver::cbrReceivedBytesSignal_ = registerSignal("cbrReceivedBytesSignal");

void CbrReceiver::initialize(int stage)
{
    cSimpleModule::initialize(stage);

    rcvTime = 0;

    if (stage == INITSTAGE_LOCAL)
    {
        mInit_ = true;
        numReceived_ = 0;
        recvBytes_ = 0;
        cbrRcvdPkt_ = registerSignal("cbrRcvdPkt");
    }
    else if (stage == INITSTAGE_APPLICATION_LAYER)
    {
        int port = par("localPort");
        EV << "CbrReceiver::initialize - binding to port: local:" << port << endl;
        if (port != -1)
        {
            socket.setOutputGate(gate("socketOut"));
            socket.bind(port);
        }
    }
}

void CbrReceiver::handleMessage(cMessage *msg)
{
    if (msg->isSelfMessage())
        return;

    Packet* pPacket = check_and_cast<Packet*>(msg);
    auto cbrHeader = pPacket->popAtFront<CbrPacket>();

    numReceived_++;
    totFrames_ = cbrHeader->getNframes(); // XXX this value can be written just once
    int pktSize = (int)cbrHeader->getPayloadSize();

    // just to make sure we do not update recvBytes AND we avoid dividing by 0
    if( simTime() > getSimulation()->getWarmupPeriod() )
    {
        recvBytes_ += pktSize;
        emit( cbrReceivedBytesSignal_ , pktSize );
    }

    simtime_t delay = simTime()-cbrHeader->getPayloadTimestamp();
    emit(cbrFrameDelaySignal_,delay );

    std::cout << "CbrReceiver::handleMessage - Packet received: FRAME[" << cbrHeader->getIDframe() << "/" << cbrHeader->getNframes() << "] with delay["<< delay << "]" << endl;

    rcvTime = rcvTime = delay;

    emit(cbrRcvdPkt_, (long)cbrHeader->getIDframe());

    delete msg;
}

void CbrReceiver::finish()
{
    double lossRate = 0;
    if(totFrames_ > 0)
        lossRate = 1.0-(numReceived_/(totFrames_*1.0));

    emit(cbrFrameLossSignal_,lossRate);

    simtime_t elapsedTime = simTime() - getSimulation()->getWarmupPeriod();
    emit( cbrReceivedThroughtput_, recvBytes_ / elapsedTime.dbl() );

    total_lossRate = total_lossRate + lossRate;
    count_total_lossRate++;

    std::cout << "###################" << endl;
    std::cout << "Packets Received: " << numReceived_ << endl;
    std::cout << "Total Packets: " << totFrames_ << endl;
    std::cout << "Packet Loss Ratio: " << lossRate << endl;
    std::cout << "Packet Loss Ratio (total): " << total_lossRate/count_total_lossRate << endl;
    std::cout << "Throughput: " << cbrReceivedThroughtput_ << endl;
    std::cout << "Received Bytes: " << recvBytes_ << endl;
    std::cout << "###################" << endl;
}



