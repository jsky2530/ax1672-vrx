package com.ax1672.vrx;

// UI-thread policy: require three consecutive polls to show or clear a warning.
// Reporting only; never changes the user's receiver or display settings.
final class PerformanceWarnings {
    private final int[] streak = new int[3];
    private final boolean[] shown = new boolean[3];
    private long previousDrops = -1;
    String update(boolean powerSave, int thermal, double iqMs, double decodeMs, long drops) {
        boolean pressure = iqMs > 5 || decodeMs > 5 || (previousDrops >= 0 && drops > previousDrops);
        previousDrops = drops;
        boolean[] active = {powerSave, thermal >= 2, pressure};
        String[] text = {"절전 켜짐 · 절전을 끄면 지연 개선에 도움",
            "발열로 성능 제한 가능 · 기기를 식혀주세요",
            "영상 처리 지연 · 콤 필터나 오디오를 꺼서 비교하세요"};
        StringBuilder result = new StringBuilder();
        for (int i = 0; i < active.length; i++) {
            streak[i] = active[i] == shown[i] ? 0 : streak[i] + 1;
            if (streak[i] >= 3) { shown[i] = active[i]; streak[i] = 0; }
            if (shown[i]) { if (result.length() > 0) result.append("\n"); result.append(text[i]); }
        }
        return result.toString();
    }
    void reset() {
        java.util.Arrays.fill(streak, 0);
        java.util.Arrays.fill(shown, false);
        previousDrops = -1;
    }
}
