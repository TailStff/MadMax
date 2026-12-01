#include "PumpSwap.h"

inline void setFlagConditionally(bool &flag, bool condition) noexcept
{
    if (flag || !condition)
        return;

    flag = true;
    return;
}

namespace MadMax
{
#pragma region Publics functions
    PumpSwap::PumpSwap(ExecutionEnv *_executionEnv, uint8_t count, uint32_t feedbackDelay, PumpSwapPersistencyValues &persistancyValues) : executionEnv(_executionEnv), count(count), feedbackDelay(feedbackDelay)
    {
        memFaults.assign(count, false);
        physicalValues.assign(count, false);

        nodes.reserve(count);
        inputsValues.reserve(count);
        statuses.reserve(count);

        // we initialize our objects necessary to expose object to outside
        // Pre-allocated to avoid heap fragmentation on each Evaluate() call
        rawInputs.reserve(count);

        selectedIndex.resize(count);

        miniScheduler = std::make_unique<MiniScheduler>(_executionEnv);

        // Default orders
        indexes.assign(count, -1);

        for (size_t i = 0; i < count; ++i)
        {
            nodes.push_back(std::make_unique<DigitalEquipment>(_executionEnv));
            inputsValues.push_back(std::make_unique<SetPumpValue>());
            statuses.push_back(
                std::make_unique<DigitalEquipmentStatus>());

            if (i < persistancyValues.data.size())
                applyPersistencyValue(i, persistancyValues.data[i]);
        }

        computeIndexes(true);
    }

    PumpSwap::~PumpSwap()
    {
        // memFaults is deleted by itself
        // physicalValues is deleted by itself
        // indexes is deleted by itself
        // miniScheduler is deleted by itself
        // inputsValues is deleted by itself
        // statuses is deleted by itself
    }

    std::vector<bool> PumpSwap::GetPhysicalValues() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return this->physicalValues;
    }

    const PumpSwapResult PumpSwap::GetPumpSwapResult() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return pumpSwapResult;
    }

    PumpSwapResult PumpSwap::Evaluate(std::function<void(std::vector<SetPumpValue *> &)> callbackFunction, std::initializer_list<bool> logicalValues, bool reevaluation, bool acknowledge)
    {
        std::lock_guard<std::mutex> lock(mutex);

        // We compute the number of pumps that are needed for optimal operation
        uint8_t requestedPumps = HelpersVectors::countTrue(logicalValues);
        uint8_t availablePumps = 0;
        uint8_t healthyAssignedPumps = 0;

        // Scheduler part
        auto dateTime = DateTimeDefinition{.Year = ANY, .Month = ANY, .Day = ANY, .DayOfWeek = ANY, .Hour = ANY, .Minute = ANY, .Second = 0};
        bool scheduledPermutation = miniScheduler->Evaluate(dateTime);

        // Get values from inputsValues and put them in rawInputs to give access to callback function
        rawInputs.clear();
        for (auto &ptr : inputsValues)
            rawInputs.push_back(ptr.get());

        // Call lambda callback with inputs values
        callbackFunction(rawInputs);

        // Compute physical values accoring to current indexes priorites array
        retreivePhysicalValues(logicalValues);

        // Flag that indicate that an actually running pump failed
        bool flagFault = false;

        // Flag that indicate that one or more pumps was recovered from fail state, it does not take in account if pump was necessary in demand
        bool flagRecovery = false;

        bool manualPermutation = reevaluation && !memReevaluation;

        for (uint8_t i = 0; i < count; i++)
        {
            nodes[i]->Evaluate(physicalValues[i], inputsValues[i]->Feedback, inputsValues[i]->Fault, acknowledge || externalAcknowledgeBit, feedbackDelay, statuses[i].get());

            bool synDef = statuses[i]->fault || statuses[i]->feedbackFault;

            if (synDef)
            {
                setFlagConditionally(flagFault, physicalValues[i]);
            }
            else
            {
                setFlagConditionally(flagRecovery, memFaults[i]);

                if (physicalValues[i])
                    healthyAssignedPumps++;

                availablePumps++;
            }

            memFaults[i] = synDef;
        }

        // We re-compute indexes if running pump is in fault, if a pump recover from fail state or if we have an external request
        if (flagFault || (flagRecovery && healthyAssignedPumps < requestedPumps) || scheduledPermutation || manualPermutation)
            computeIndexes(scheduledPermutation || manualPermutation);

        enumCapacityState capacityState = getCapacityState(availablePumps, requestedPumps);

        memReevaluation = reevaluation;

        // Reset external ack flag
        externalAcknowledgeBit = false;

        std::vector<DigitalEquipmentStatus> statusesCopy;

        statusesCopy.reserve(statuses.size());

        for (const auto &status : statuses)
        {
            statusesCopy.push_back(*status);
        }

        // Set pumpSwapResult return value
        pumpSwapResult.AvailablePumps = availablePumps;
        pumpSwapResult.RequestedPumps = requestedPumps;
        pumpSwapResult.RunningPumps = healthyAssignedPumps;
        pumpSwapResult.CapacityState = capacityState;
        pumpSwapResult.TotalPumps = count;
        pumpSwapResult.PumpsStatus = statusesCopy;

        return pumpSwapResult;
    }

    void PumpSwap::ResetAllStartCounts()
    {
        std::lock_guard<std::mutex> lock(mutex);
        resetAllStartCounts();
    }

    void PumpSwap::ResetAllRuntimes()
    {
        std::lock_guard<std::mutex> lock(mutex);
        resetAllRuntimes();
    }

    void PumpSwap::TriggerResetAction()
    {
        std::lock_guard<std::mutex> lock(mutex);
        resetAllRuntimes();
        resetAllStartCounts();
    }

    void PumpSwap::TriggerAcknowledge()
    {
        std::lock_guard<std::mutex> lock(mutex);
        externalAcknowledgeBit = true;
    }

    void PumpSwap::GetBytesFromData(std::vector<uint8_t> &data) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        PumpSwapPersistencyValues persistencyValues;
        getPersistencyValues(persistencyValues);

        size_t size = persistencyValues.data.size() * sizeof(PumpSwapPersistencyValue);
        data.resize(size);

        if (!persistencyValues.data.empty())
            memcpy(data.data(), persistencyValues.data.data(), size);
    }

    void PumpSwap::SetDataFromBytes(std::vector<uint8_t> &data)
    {
        std::lock_guard<std::mutex> lock(mutex);

        const size_t expectedSize = GetSerializedSize(count);
        if (data.size() != expectedSize)
            return;

        const size_t recordSize = sizeof(PumpSwapPersistencyValue);

        for (size_t i = 0; i < count; ++i)
        {
            PumpSwapPersistencyValue value{};
            const size_t offset = i * recordSize;

            memcpy(&value, data.data() + offset, recordSize);

            applyPersistencyValue(i, value);
        }

        // Refresh standby priorities while preserving healthy pumps already running.
        computeIndexes(false);
    }
#pragma endregion Publics functions

#pragma region Privates functions
    void PumpSwap::computeIndexes(bool recomputeAllFlag)
    {
        // Array that keep selection state, all already selected won't be selected more than once
        std::fill(selectedIndex.begin(), selectedIndex.end(), false);

        uint8_t startSearch = 0;

        if (recomputeAllFlag)
        {
            // Set all indexes to -1 (no value)
            for (uint8_t i = 0; i < count; i++)
                indexes[i] = -1;
        }
        else
        {
            for (uint8_t i = 0; i < count; i++)
            {
                if (indexes[i] == -1)
                    continue;

                bool synDef = this->statuses[indexes[i]]->fault || this->statuses[indexes[i]]->feedbackFault;

                if (this->statuses[indexes[i]]->output && !synDef && !selectedIndex[indexes[i]])
                {
                    indexes[startSearch++] = indexes[i];
                    selectedIndex[indexes[i]] = true;
                }
            }
        }

        // Iteration for candidates
        for (uint8_t i = startSearch; i < count; i++)
        {
            int nextCandidate = -1;
            uint64_t minimalRT = std::numeric_limits<uint64_t>::max();
            for (uint8_t j = 0; j < count; j++)
            {
                bool synDef = statuses[j]->fault || statuses[j]->feedbackFault;

                // minimalRT is uint64_t max at start, we can keep tracking of runtime data under this max that is enough to keep pump runtime
                if (!synDef && !selectedIndex[j] && this->statuses[j]->runTimeValue < minimalRT)
                {
                    nextCandidate = j;
                    minimalRT = this->statuses[j]->runTimeValue;
                }
            }

            if (nextCandidate != -1)
            {
                indexes[i] = nextCandidate;
                selectedIndex[nextCandidate] = true;
            }
            else
                indexes[i] = -1;
        }
    }

    void PumpSwap::retreivePhysicalValues(std::initializer_list<bool> logicalValues)
    {
        // Reset all internal physical values
        std::fill(physicalValues.begin(), physicalValues.end(), false);

        auto it = indexes.cbegin();
        for (const auto value : logicalValues)
        {
            // If -1 value is find, no need to go further
            if (it == indexes.cend() || *it == -1)
                break;

            // Set the value
            physicalValues[*it] = value;
            ++it;
        }
    }

    enumCapacityState PumpSwap::getCapacityState(uint8_t availablePumps, uint8_t requestedPumps)
    {
        if (availablePumps == count)
            return enumCapacityState::Optimal;

        if (availablePumps >= requestedPumps)
            return enumCapacityState::Degraded;

        if (availablePumps == 0)
            return enumCapacityState::Critical;

        return enumCapacityState::Insufficient;
    }

    void PumpSwap::getPersistencyValues(PumpSwapPersistencyValues &persistencyValues) const
    {
        persistencyValues.data.clear();
        for (uint8_t i = 0; i < count; i++)
            persistencyValues.data.push_back({.runTime = statuses[i]->runTimeValue, .startCount = statuses[i]->startCountValue});
    }

    void PumpSwap::applyPersistencyValue(size_t index, const PumpSwapPersistencyValue &value)
    {
        nodes[index]->SetRuntime(value.runTime);
        nodes[index]->SetStartCount(value.startCount);

        statuses[index]->runTimeValue = value.runTime;
        statuses[index]->startCountValue = value.startCount;
    }

    void PumpSwap::resetAllStartCounts()
    {
        for (uint8_t i = 0; i < count; i++)
            nodes[i]->SetStartCount(0);
    }

    void PumpSwap::resetAllRuntimes()
    {
        for (uint8_t i = 0; i < count; i++)
            nodes[i]->SetRuntime(0);
    }
#pragma endregion Privates functions
}