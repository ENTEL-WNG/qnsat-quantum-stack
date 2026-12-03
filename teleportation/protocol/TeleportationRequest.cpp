/***********************************************************************************************//**
 *  TeleportationRequest implementation.
 *  @class      TeleportationRequest
 *  @author     QNSat - David F. Marín (DFM), david.francisco.marin@estudiantat.upc.edu
 *  @date       2026-jun-05
 *  @copyright  This file is part of a project developed at Nano-Satellite and Payload Laboratory
 *              (NanoSat Lab), Universitat Politècnica de Catalunya - UPC BarcelonaTech.
 **************************************************************************************************/

#include "TeleportationRequest.hpp"

namespace ns3
{

TeleportationRequest::TeleportationRequest(int src, int dst, int qid)
    : m_source(src),
      m_destination(dst),
      m_qubitId(qid)
{
}

int TeleportationRequest::GetSource() const { return m_source; }
int TeleportationRequest::GetDestination() const { return m_destination; }
int TeleportationRequest::GetQubitId() const { return m_qubitId; }

}