// Copyright (C) 2026 Andreas Baierl <ichgeh@imkreisrum.de>
// SPDX-License-Identifier: GPL-2.0-only
#include <vdr/tools.h>
#include "common.h"
#include <atomic>
#include <thread>
int StubLogLevel = 0; cVtSatipConfig VtSatipConfig;
static int fails=0;
#define CHECK(c,m) do{ if(!(c)){printf("FAIL: %s\n",m);++fails;}else printf("ok:   %s\n",m);}while(0)
int main(){
  cVtSatipConfig c;
  CHECK(c.ParseCaIds("0x1830,0x1843;0x0500") && c.caids[0][1]==0x1843 && c.caids[1][0]==0x500 && c.caids[1][1]==0, "CA IDs parsed");
  CHECK(strcmp(*c.CaIdsString(), "0x1830,0x1843;0x0500")==0, "CA IDs formatted back");
  int ch[]={0x1843,0}; int other[]={0x9999,0};
  CHECK(c.SlotProvidesCa(1,ch) && !c.SlotProvidesCa(2,ch) && !c.SlotProvidesCa(1,other) && !c.SlotProvidesCa(0,ch), "slot provides CA");
  { // SID filter per slot
    int sidCh[] = {0x1843, 0};
    CHECK(c.ParseSids("4911,0x14ed;;7") && c.sids[0].size() == 2 && c.sids[0][1] == 0x14ed && c.sids[1].empty() && c.sids[2][0] == 7, "SID lists parsed");
    CHECK(strcmp(*c.SidsString(), "4911,5357;;7") == 0, "SID lists formatted back");
    CHECK(c.SlotProvidesCa(1, sidCh, 4911) && !c.SlotProvidesCa(1, sidCh, 1234) && c.SlotProvidesCa(1, sidCh, 0), "slot 1 restricted to its SIDs");
    CHECK(c.ParseCaIds("0x1830,0x1843;0x1843") && c.SlotProvidesCa(2, sidCh, 1234), "slot without SID list takes every service");
    { // the setup menu replaces the lists while other threads ask (run under TSan/ASan to see the point)
      std::atomic<bool> stop(false);
      std::atomic<long> asked(0);
      int ids[] = { 0x1830, 0 };
      std::thread reader([&]{ while (!stop) { c.SlotProvidesCa(1, ids, 4911); (void)*c.SidsString(); ++asked; } });
      for (int i = 0; i < 2000; ++i)
          c.ParseSids(i % 2 ? "4911,0x14ed;;7" : "1,2,3,4,5,6,7,8;9");
      stop = true;
      reader.join();
      CHECK(asked > 0, "SID lists can be replaced while they are read");
    }
    CHECK(!c.ParseSids("abc") && !c.ParseSids("0") && c.sids[0].size() == 2, "invalid SID list rejected, old value kept");
    CHECK(c.ParseSids("") && c.sids[0].empty(), "empty list clears the restriction");
    c.ParseCaIds("0x1830,0x1843;0x0500");
  }
  CHECK(!c.ParseCaIds("0xZZ") && c.caids[0][0]==0x1830, "invalid list rejected, old value kept");
  CHECK(!c.ParseCaIds("1;2;3;4;5"), "too many slots rejected");
  CHECK(c.ParseCiSlots("1,0,2") && c.ciSlot[0]==1 && c.ciSlot[1]==0 && c.ciSlot[2]==2, "CI slot assignment");
  CHECK(!c.ParseCiSlots("9"), "invalid CI slot rejected");
  cVtSatipConfig s;
  CHECK(s.SetupParse("AllPids", "1") && s.allPids, "setup: all PIDs");
  CHECK(s.SetupParse("FrontendDevice1", "3") && s.frontend[1] == 3 && !s.SetupParse("FrontendDevice1", "99") && s.frontend[1] == 3, "setup: frontend per device");
  CHECK(s.SetupParse("EnableCIExtension", "1") && s.ciExtension, "setup: CI extension");
  CHECK(s.SetupParse("CAIDs", "0x1830;0x500") && s.caids[1][0] == 0x500, "setup: CA IDs");
  CHECK(!s.SetupParse("CAIDs", "bogus") && s.caids[1][0] == 0x500, "setup: invalid CA IDs rejected");
  CHECK(s.SetupParse("CISlotDevice1", "2") && s.ciSlot[1] == 2 && !s.SetupParse("CISlotDevice1", "9") && s.ciSlot[1] == 2, "setup: CI slot per device");
  CHECK(s.SetupParse("Discovery", "-1") && s.UseDiscovery() && s.SetupParse("Discovery", "0") && !s.UseDiscovery() && s.SetupParse("Discovery", "1") && s.UseDiscovery(), "setup: discovery modes");
  CHECK(s.SetupParse("EnableEITScan", "0") && s.eitScan == 0 && s.SetupParse("DisconnectIdle", "0") && !s.disconnectIdle && s.SetupParse("Trace", "1") && s.trace == 1 && s.SetupParse("CIRestart", "0") && !s.ciRestart, "setup: simple switches");
  CHECK(cVtSatipConfig().eitScan == -1, "EPG scan: automatic by default");
  CHECK(VtSatipEitAllowed(1, true) && VtSatipEitAllowed(1, false) && !VtSatipEitAllowed(0, false) && !VtSatipEitAllowed(0, true), "EPG scan: yes and no are taken as they are");
  CHECK(VtSatipEitAllowed(-1, true) && !VtSatipEitAllowed(-1, false), "EPG scan: automatic only if a kind of reception is left uncovered");
  {
    int sat = 1 << VTSATIP_MEDIUM_SAT, terr = 1 << VTSATIP_MEDIUM_TERR, cable = 1 << VTSATIP_MEDIUM_CABLE;
    CHECK(!VtSatipUncoveredMedia(sat | cable, sat | cable) && !VtSatipUncoveredMedia(sat, sat | terr) && !VtSatipUncoveredMedia(0, 0), "EPG scan: all kinds covered by the local cards");
    CHECK(VtSatipUncoveredMedia(sat | cable, sat) && VtSatipUncoveredMedia(sat, 0) && VtSatipUncoveredMedia(sat | terr, terr), "EPG scan: a kind without a local scanner is left to SAT>IP");
  }
  { cVtSatipConfig d;
    CHECK(d.eitDevice[0] == -1 && VtSatipEitSetting(d.eitDevice[0], 0) == 0 && VtSatipEitSetting(d.eitDevice[0], -1) == -1, "EPG scan per device: follows the general setting by default");
    CHECK(d.SetupParse("EpgScanDevice1", "1") && d.eitDevice[1] == 1 && VtSatipEitSetting(d.eitDevice[1], 0) == 1, "EPG scan per device: yes overrides a general no");
    CHECK(d.SetupParse("EpgScanDevice2", "0") && d.eitDevice[2] == 0 && VtSatipEitSetting(d.eitDevice[2], 1) == 0, "EPG scan per device: no overrides a general yes");
    CHECK(d.SetupParse("EpgScanDevice2", "-1") && d.eitDevice[2] == -1 && !d.SetupParse("EpgScanDevice99", "1"), "EPG scan per device: -1 goes back, bad device number rejected");
  }
  CHECK(s.SetupParse("EnableEITScan", "-1") && s.eitScan == -1 && s.SetupParse("EnableEITScan", "1") && s.eitScan == 1, "setup: EPG scan modes");
  CHECK(s.SetupParse("Transport", "1") && s.transport == VTSATIP_TRANSPORT_MULTICAST && !s.SetupParse("Transport", "7") && s.SetupParse("Transport", "2") && s.transport == VTSATIP_TRANSPORT_TCP, "setup: transport");
  CHECK(!s.SetupParse("Nonsense", "1"), "setup: unknown names are reported");
  { // release of unused streams
    { cVtSatipConfig d; CHECK(d.idleTimeout == 30 && d.disconnectIdle, "idle: default 30 s, enabled"); }
    CHECK(s.SetupParse("IdleTimeout", "45") && s.idleTimeout == 45 && !s.SetupParse("IdleTimeout", "2") && !s.SetupParse("IdleTimeout", "99999") && s.idleTimeout == 45, "setup: idle timeout (5-3600 s)");
    CHECK(!VtSatipIdleExpired(100000, 90000, 20) && VtSatipIdleExpired(110000, 90000, 20) && VtSatipIdleExpired(150000, 90000, 20), "idle: expires after the timeout");
    CHECK(VtSatipStartReady(false, 0, 0, 5000) && VtSatipStartReady(true, 1, 0, 5000) && !VtSatipStartReady(true, 0, 4999, 5000) && VtSatipStartReady(true, 0, 5000, 5000), "start: ready without discovery, with a server, or after the wait");
    CHECK(!VtSatipIdleExpired(1000, 5000, 20) && !VtSatipIdleExpired(200000, 0, 0), "idle: clock going back or timeout 0 never expires");
    CHECK(!VtSatipStalled(true, 4999, 0, 5000) && VtSatipStalled(true, 5000, 0, 5000), "stall: no packet for the timeout");
    CHECK(!VtSatipStalled(false, 0, 9999, 5000) && VtSatipStalled(false, 0, 10000, 5000), "stall: nothing at all is allowed twice the timeout");
    CHECK(!VtSatipStalled(true, 100000, 0, 0) && !VtSatipStalled(false, 0, 100000, -1), "stall: timeout 0 switches the check off");
    { cVtSatipConfig fresh; CHECK(fresh.stallTimeoutMs == 5000, "stall: default 5 s"); }
    }
  { // delivery system names shown by femon (DeviceType)
    CHECK(strcmp(VtSatipSystemName("src=1&freq=11494&pol=h&ro=0.35&msys=dvbs2&mtype=8psk&sr=22000&fec=23", VTSATIP_MEDIUM_SAT), "DVB-S2") == 0, "type: DVB-S2");
    CHECK(strcmp(VtSatipSystemName("src=1&freq=12544&pol=h&ro=0.35&msys=dvbs&mtype=qpsk&plts=off&sr=22000&fec=56", VTSATIP_MEDIUM_SAT), "DVB-S") == 0, "type: DVB-S (not mistaken for dvbs2)");
    CHECK(strcmp(VtSatipSystemName("freq=506&bw=8&msys=dvbt2&tmode=32k&mtype=256qam&plp=0", VTSATIP_MEDIUM_TERR), "DVB-T2") == 0, "type: DVB-T2");
    CHECK(strcmp(VtSatipSystemName("freq=330&msys=dvbc&mtype=256qam&sr=6900", VTSATIP_MEDIUM_CABLE), "DVB-C") == 0, "type: DVB-C");
    CHECK(strcmp(VtSatipSystemName("msys=dvbc2", VTSATIP_MEDIUM_CABLE), "DVB-C2") == 0, "type: DVB-C2 at the end of the string");
    CHECK(strcmp(VtSatipSystemName("freq=1", VTSATIP_MEDIUM_TERR), "DVB-T2") == 0 && strcmp(VtSatipSystemName(NULL, VTSATIP_MEDIUM_SAT), "DVB-S2") == 0, "type: no msys -> best system of the medium");
    CHECK(VtSatipSystemName(NULL, -1) == NULL && VtSatipSystemName("msys=bogus", -1) == NULL, "type: unknown -> NULL");
    }
  printf("%s\n", fails?"SOME TESTS FAILED":"ALL TESTS PASSED"); return fails; }
