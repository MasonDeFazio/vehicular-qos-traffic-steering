#include <assert.h>
#include "stack/phy/layer/LtePhyUe.h"
#include <ctime>
#include <vector>
#include <numeric>
#include <iostream>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include "calParameter.h"

double bsLoadCal1Weighted;
const int NUM_TOWERS = 6;
double bsLoad[NUM_TOWERS] = {0};  // Use an array to store bsLoad values
double bsLoadCal1[NUM_TOWERS] = {0};
double minLoad = -4;
double minTowerLoad, avgLoad, sumbsLoadCal1, towerCount;
double towerLoad_cur_simtime = 0, eachTowerLoad_cur_simtime = 0;

calParameter::calParameter()
{
    //constructor
}
calParameter::~calParameter()
{
    //destructor
}

void calParameter::writeIntValueFile(const std::string& filename, int value, bool append)
{
    std::ios::openmode mode = std::ios::out;
    if (append)
        mode |= std::ios::app;
    else
        mode |= std::ios::trunc;

    std::ofstream out(filename.c_str(), mode);
    if (!out.is_open()) {
        std::cerr << "calParameter::writeIntValueFile - Error opening file: " << filename << std::endl;
        return;
    }

    out << value << "\n";
    out.close();
}
void calParameter::writeDoubleValueFile(
    const std::string& filename,
    double value,
    bool append
)
{
    std::ofstream file;

    if (append)
        file.open(filename, std::ios::out | std::ios::app);
    else
        file.open(filename, std::ios::out | std::ios::trunc);

    if (!file.is_open())
    {
        std::cerr
            << "Could not open file for writing: "
            << filename
            << std::endl;

        return;
    }

    file << std::setprecision(15)
         << value
         << "\n";

    file.close();
}

double calParameter::calculateEachTowerLoad(UserControlInfo* lteInfo, LteAirFrame* frame)
{
    int index = lteInfo->getSourceId()-1;
//    std::cout << "TowerId: " << index + 1 << endl;

    int totalVehicles = 10;
    //int totalVehicles = (int)getDoubleValueFile(calParameter_filePath+"nodeCount.txt");
//    std::cout << "totalVehicles: " << totalVehicles << endl;
    if (bsLoad[index]<totalVehicles)
        bsLoad[index]++;
//    std::cout << "Tower Load (bsLoad): " << bsLoad[index] << endl;

    bsLoadCal1Weighted = (bsLoad[index] + 6) / (std::accumulate(bsLoad, bsLoad + NUM_TOWERS, 0) + 6);
//    if (simTime().dbl() != eachTowerLoad_cur_simtime)
    if((int)simTime().dbl() % 3 == 0)
    {
        bsLoad[index] = {0};
        bsLoadCal1Weighted = 0;
//        eachTowerLoad_cur_simtime = simTime().dbl();
    }
    towerLoad_global = bsLoadCal1Weighted;


/*    //PRINT
    std::cout << "\n[TOWER LOADS] ";

    for (int i = 0; i < NUM_TOWERS; i++) {

        double total =
            std::accumulate(bsLoad, bsLoad + NUM_TOWERS, 0.0);

        double load = 0.0;

        if (total > 0)
            load = bsLoad[i] / total;

        std::cout << "Tower " << (i + 1)
                  << "=" << load << "  ";
    }

    std::cout << std::endl;*/


    return bsLoadCal1Weighted;
}

//void calParameter::calculateTowerLoad(UserControlInfo* lteInfo, LteAirFrame* frame)
//{
//    int index = lteInfo->getSourceId()-1;
//    std::cout << "Tower Id: " << index << endl;
//    bsLoad[index]++;
//    std::cout << "Tower Load (bsLoad): " << bsLoad[index] << endl;
//    bsLoadCal1Weighted = (bsLoad[index] + 4) / (std::accumulate(bsLoad, bsLoad + NUM_TOWERS, 0) + 4);
//
//    if (simTime().dbl() != towerLoad_cur_simtime)   //high value means better, less vehicle connected
//    {
//        minTowerLoad = towerLoad(frame, lteInfo);
//        towerCount++;
//    }
//    sumbsLoadCal1 = bsLoadCal1Weighted + minTowerLoad;
//    if((int)simTime().dbl() % 5 == 0)
//    {
//        avgLoad = sumbsLoadCal1 / 4;
//        avgLoad = 1 - avgLoad;
//        sumbsLoadCal1 = 0;
//        towerCount = 0;
//        towerLoad_cur_simtime = simTime().dbl();
//    }
//}

//double calParameter::towerLoad(LteAirFrame* frame, UserControlInfo* lteInfo)
//{
//    int flag = 0;
//    int minLoadTower = 0;
//    for (int i = 0; i < NUM_TOWERS; i++) {
//        bsLoadCal1[i] = (bsLoad[i] + 4) / (std::accumulate(bsLoad, bsLoad + NUM_TOWERS, 0) - bsLoad[i] + 4);
//        if (bsLoadCal1[i] >= minLoad && flag!=1) {
//            minLoad = bsLoadCal1[i];
//            minLoadTower = bsLoad[i];
//            flag = 1;
//        }
//    }
//    std::cout << "Tower Id: " << minLoadTower << " Min Tower Load among All Towers: " << minLoad << endl;
//
//    std::fill(std::begin(bsLoad), std::end(bsLoad), 0);
//    towerLoad_cur_simtime = simTime().dbl();
//
//    return minLoad;
//}

double calParameter::getDoubleValueFile(std::string filepath)
{
    std::ifstream file(filepath);
    std::string valueData;
    double valueDouble = 0;
    while (std::getline (file, valueData))
    {
        valueDouble = atof(valueData.c_str());
    }
    file.close();
    return valueDouble;
}
