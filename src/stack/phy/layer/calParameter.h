#include "common/LteControlInfo.h"
#include "stack/phy/ChannelModel/LteChannelModel.h"
#include <assert.h>
#include <inet/common/INETDefs.h>
#include <ctime>
#include <vector>
#include <numeric>

#ifndef STACK_PHY_LAYER_CALPARAMETER_H_
#define STACK_PHY_LAYER_CALPARAMETER_H_


class calParameter {
public:
    calParameter();
    virtual ~calParameter();

    static const int NUM_TOWERS = 6;
    double bsLoad[NUM_TOWERS] = {0};
    double towerLoad_global = 0;
    std::string calParameter_filePath = "/home/mason/Research/Project_MultiRAT_TS_Original/simu5G/src/DataFiles/";

//    void calculateTowerLoad(UserControlInfo* lteInfo, LteAirFrame* frame);
//    double towerLoad(LteAirFrame* frame, UserControlInfo* lteInfo);
    double getDoubleValueFile(std::string filepath);
    double calculateEachTowerLoad(UserControlInfo* lteInfo, LteAirFrame* frame);
    void writeIntValueFile(const std::string& filename, int value, bool append = false);
    void writeDoubleValueFile(
        const std::string& filename,
        double value,
        bool append = false
    );
};

#endif
