package com.ax1672.vrx;
public final class PerformanceWarningsTest {
    public static void main(String[] args) {
        PerformanceWarnings p=new PerformanceWarnings();
        assert p.update(true,2,9,0,0).isEmpty();
        assert p.update(true,2,9,0,0).isEmpty();
        String s=p.update(true,2,9,0,0);
        assert s.contains("절전")&&s.contains("발열")&&s.contains("처리 지연");
        assert !p.update(false,0,0,0,0).isEmpty();
        assert !p.update(false,0,0,0,0).isEmpty();
        assert p.update(false,0,0,0,0).isEmpty();
        p.reset();assert p.update(false,0,0,0,100).isEmpty();
        p.update(false,0,0,0,101);p.update(false,0,0,0,102);
        assert p.update(false,0,0,0,103).contains("처리 지연");
        p.reset();assert p.update(false,1,0,0,0).isEmpty();
        System.out.println("PASS: warning debounce, recovery, cumulative-drop deltas, reset");
    }
}
