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
package simu5g.simulations.NR.MultiRATHO_v5;

import inet.networklayer.configurator.ipv4.Ipv4NetworkConfigurator;
import inet.networklayer.ipv4.RoutingTableRecorder;
import inet.node.ethernet.Eth10G;
import inet.node.inet.Router;
import inet.node.inet.StandardHost;
import simu5g.common.binder.Binder;
import simu5g.common.carrierAggregation.CarrierAggregation;
import simu5g.nodes.eNodeB;
import simu5g.nodes.NR.gNodeB;
import simu5g.nodes.NR.NRUe;
import simu5g.nodes.PgwStandard;
import simu5g.nodes.backgroundCell.BackgroundCell;
import simu5g.world.radio.LteChannelControl;

import simu5g.stack.federated.FederatedServer;

import simu5g.nodes.cars.NRCar;
import org.car2x.veins.subprojects.veins_inet.VeinsInetManager;

// MultiCell_withgNodeB
//
// This network represents the deployment option 3a in 3GPP 38.801
// A gNodeB is serving as secondary node for a LTE eNodeB, which is connected
// to the LTE EPC. All data-plane traffic goes through the LTE eNodeB 
//

network MultiRATHO_v5
{
    parameters:
        int numUe = default(1);
        int numBgCells = default(0);
        @display("i=block/network2;bgb=,2000;bgi=background/pisa");
    submodules:
        channelControl: LteChannelControl {
            @display("p=104.52,62.712;is=s");
        }
        routingRecorder: RoutingTableRecorder {
            @display("p=106.128,131.856;is=s");
        }
        configurator: Ipv4NetworkConfigurator {
            @display("p=50.993748,172.88126");
        }
        binder: Binder {
            @display("p=106.128,334.464;is=s");
        }
        carrierAggregation: CarrierAggregation {
            @display("p=106.128,418.08;is=s");
        }
        server: StandardHost {
            @display("p=273.36002,48.24;is=n;i=device/server");
        }
        router: Router {
            @display("p=393.96,46.632;i=device/smallrouter");
        }
        pgw: PgwStandard {
            @display("p=529.8375,49.75;is=n");
        }
        eNodeB1: eNodeB {
            @display("p=363.175,277.35626;is=vl");
        }
        eNodeB2: eNodeB {
            @display("p=692.76874,277.35626;is=vl");
        }
        gNodeB11: gNodeB {
            @display("p=527.35,461.43124;is=vl");
        }     
        gNodeB12: gNodeB {
            @display("p=856.9437,461.43124;is=vl");
        }
        gNodeB21: gNodeB {
            @display("p=527.35,461.43124;is=vl");
        }     
        gNodeB22: gNodeB {
            @display("p=856.9437,461.43124;is=vl");
        }
        bgCell[numBgCells]: BackgroundCell {
            @display("p=998.568,107.736;is=vl");
        }
        ue[numUe]: NRUe {
            @display("p=526.10626,334.56876");
        }
        veinsManager: VeinsInetManager {
            @display("p=50,227;is=s");
        }
        car[0]: NRCar {
            @display("p=100.100;is=vl");
        }
        
    	qosManager: simu5g.stack.ip2nic.QoSManager;
    	
    	flServer: FederatedServer {
            @display("p=900,300");
        }
    connections:
        server.pppg++ <--> Eth10G <--> router.pppg++;
        router.pppg++ <--> Eth10G <--> pgw.filterGate;
        pgw.pppg++ <--> Eth10G <--> eNodeB1.ppp;
        pgw.pppg++ <--> Eth10G <--> eNodeB2.ppp;

        //# X2 connections
        eNodeB1.x2++ <--> Eth10G <--> eNodeB2.x2++;
        eNodeB1.x2++ <--> Eth10G <--> gNodeB11.x2++;
        eNodeB1.x2++ <--> Eth10G <--> gNodeB12.x2++;
        eNodeB2.x2++ <--> Eth10G <--> gNodeB21.x2++;
        eNodeB2.x2++ <--> Eth10G <--> gNodeB22.x2++;
}
