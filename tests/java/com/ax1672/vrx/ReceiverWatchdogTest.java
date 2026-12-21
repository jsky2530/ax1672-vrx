package com.ax1672.vrx;
import java.util.concurrent.*;
public final class ReceiverWatchdogTest {
 public static void main(String[] args)throws Exception {
  assert ReceiverWatchdog.reason(14000,14000,14000,14000).isEmpty();
  assert ReceiverWatchdog.reason(16000,6001,100,100).equals("control_timeout");
  assert ReceiverWatchdog.reason(16000,0,3001,0).equals("telemetry_timeout");
  assert ReceiverWatchdog.reason(16000,0,100,3001).equals("iq_stalled");
  // Fresh IQ without a decodable frame (VTX off/weak) is never a reset reason.
  assert ReceiverWatchdog.reason(600000,10,500,500).isEmpty();
  ControlExecutor commands=new ControlExecutor();CountDownLatch entered=new CountDownLatch(1),release=new CountDownLatch(1);
  commands.execute(()->{entered.countDown();try{release.await();}catch(InterruptedException e){Thread.currentThread().interrupt();}});
  assert entered.await(1,TimeUnit.SECONDS);Thread.sleep(30);assert commands.busyMillis()>=20;
  release.countDown();commands.shutdown();assert commands.awaitTermination(1,TimeUnit.SECONDS);assert commands.busyMillis()==0;
  System.out.println("PASS: initialization grace, blocked-control heartbeat, stalled telemetry/IQ, no RF-loss reset, command completion");
 }
}
