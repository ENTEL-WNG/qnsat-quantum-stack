/***********************************************************************************************//**
 *  TeleportationRequest — immutable value object that describes a single teleportation request,
 *  bundling the source node ID, destination node ID, and the ID of the qubit to be teleported.
 *  Used by TeleportationClient to initiate and track a teleportation session.
 *
 *  @class      TeleportationRequest
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu
 *  @date       2026-jun-05
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#pragma once

namespace ns3
{

class TeleportationRequest
{
public:
    TeleportationRequest(int src, int dst, int qid);

    int GetSource() const;
    int GetDestination() const;
    int GetQubitId() const;

private:
    int m_source;
    int m_destination;
    int m_qubitId;
};

}