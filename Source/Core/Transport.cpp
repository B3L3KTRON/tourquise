#include "Transport.h"

namespace torquise
{
void Transport::prepare (double sr)
{
    sampleRate = sr > 0.0 ? sr : 44100.0;
    reset();
}

void Transport::reset()
{
    samplesToNextStep = 0.0;
    stepCounter = 0;
    samplePosition = 0;
    linearSteps = 0.0;
    blockStartSteps = 0.0;
    currentStep.store (-1);
}

} // namespace torquise
