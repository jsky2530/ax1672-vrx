package com.ax1672.vrx;
/** Monotonic timing policy. Missing RF video is deliberately not an input. */
final class ReceiverWatchdog {
    static String reason(long sinceStart,long controlBusy,long sinceTelemetry,long sinceSamples) {
        if(sinceStart<=15000)return ""; // USB bring-up has a separate grace period.
        if(controlBusy>6000)return "control_timeout";
        if(sinceTelemetry>3000)return "telemetry_timeout";
        if(sinceSamples>3000)return "iq_stalled";
        return "";
    }
}
