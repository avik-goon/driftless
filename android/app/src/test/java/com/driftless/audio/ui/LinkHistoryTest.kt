package com.driftless.audio.ui

import com.driftless.audio.nativeengine.TelemetrySnapshot
import org.junit.Test

class LinkHistoryTest {
    @Test fun scale() {
        val samples = mutableListOf<TelemetrySnapshot>()
        check(samples.chartCeiling() == 10f)
        samples.record(TelemetrySnapshot())
        check(samples.chartCeiling() == 10f)
        samples.record(TelemetrySnapshot(jitterMs = 22.3f))
        check(samples.chartCeiling() == 23f)
        samples.record(TelemetrySnapshot(rttMs = 40f))
        check(samples.chartCeiling() == 40f)
    }

    @Test fun eviction() {
        val samples = mutableListOf<TelemetrySnapshot>()
        samples.record(TelemetrySnapshot(rttMs = 200f))
        repeat(60) { samples.record(TelemetrySnapshot(rttMs = it.toFloat())) }
        check(samples.size == 60)
        check(samples.map { it.rttMs } == (0..59).map { it.toFloat() })
        check(samples.chartCeiling() == 59f)
    }
}
