#pragma once
#include <math.h>

// Analytic critically damped spring. Direction changes preserve velocity.
bool approach(float& value,float& velocity,float target,float rate,float dt) {
    if (value==target && velocity==0) return false;
    float distance=value-target;
    float impulse=velocity+distance*rate;
    float decay=expf(-rate*dt);
    value=target+(distance+impulse*dt)*decay;
    velocity=(velocity-impulse*rate*dt)*decay;
    if (fabsf(value-target)<.001f && fabsf(velocity)<.035f) {
        value=target;
        velocity=0;
    }
    return true;
}

double seconds() {
    LARGE_INTEGER ticks,frequency;
    QueryPerformanceCounter(&ticks);
    QueryPerformanceFrequency(&frequency);
    return double(ticks.QuadPart)/frequency.QuadPart;
}
