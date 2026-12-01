#include <array>
#include <cstdint>
#include <vector>

// unity_config.h is optional. Do not require it unless the project explicitly
// supplies a build configuration for Unity.
#ifdef UNITY_INCLUDE_CONFIG_H
#undef UNITY_INCLUDE_CONFIG_H
#endif
#include <unity.h>
#include "ExecutionEnv.h"
#include "PumpSwap.h"

using namespace MadMax;

namespace
{
    class FakeClock final : public ExecutionEnv
    {
    public:
        void AdvanceOneCycle() { ++ticks_; }
    };

    struct Inputs
    {
        std::array<bool, 4> feedback{};
        std::array<bool, 4> fault{};

        void WriteTo(std::vector<SetPumpValue *> &values) const
        {
            for (size_t i = 0; i < values.size(); ++i)
            {
                values[i]->Feedback = feedback[i];
                values[i]->Fault = fault[i];
            }
        }
    };

    PumpSwapPersistencyValues makePersistency(const std::array<uint64_t, 4> &runtime,
                                              const std::array<uint64_t, 4> &starts = {})
    {
        PumpSwapPersistencyValues result;
        for (size_t i = 0; i < runtime.size(); ++i)
            result.data.push_back({.runTime = runtime[i], .startCount = starts[i]});
        return result;
    }

    PumpSwapResult evaluate(PumpSwap &swap, const Inputs &inputs,
                            std::initializer_list<bool> demands,
                            bool reevaluation = false, bool acknowledge = false)
    {
        return swap.Evaluate(
            [&inputs](std::vector<SetPumpValue *> &values)
            { inputs.WriteTo(values); },
            demands, reevaluation, acknowledge);
    }

    void assertBytesEqual(const std::vector<uint8_t> &expected,
                          const std::vector<uint8_t> &actual)
    {
        TEST_ASSERT_EQUAL_UINT32(expected.size(), actual.size());
        TEST_ASSERT_EQUAL_UINT8_ARRAY(expected.data(), actual.data(), expected.size());
    }
}

// Verifies that the first requested pump is selected from the available pumps
// with the lowest persisted runtime, rather than by physical array position.
// Test valid
void test_initial_priority_uses_lowest_runtime()
{
    FakeClock clock;
    auto persisted = makePersistency({300, 100, 200, 400});
    PumpSwap swap(&clock, 4, 10000, persisted);
    Inputs inputs;

    const auto result = evaluate(swap, inputs, {true, false, false, false});

    TEST_ASSERT_EQUAL_UINT8(1, result.RequestedPumps);
    TEST_ASSERT_EQUAL_UINT8(4, result.AvailablePumps);
    TEST_ASSERT_EQUAL_UINT8(1, result.RunningPumps);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(enumCapacityState::Optimal), static_cast<int>(result.CapacityState));
    TEST_ASSERT_FALSE(result.PumpsStatus[0].output);
    TEST_ASSERT_TRUE(result.PumpsStatus[1].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[2].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[3].output);
}

// Verifies that runtime advances by one configured cycle for each evaluation
// with active feedback, and remains unchanged while feedback is inactive.
void test_runtime_increments_only_while_feedback_is_active()
{
    FakeClock clock;
    auto persisted = makePersistency({500, 1000, 1500, 2000});
    PumpSwap swap(&clock, 4, 10000, persisted);
    Inputs inputs;

    auto result = evaluate(swap, inputs, {false, false, false, false});
    TEST_ASSERT_EQUAL_UINT64(500, result.PumpsStatus[0].runTimeValue);

    clock.AdvanceOneCycle();
    inputs.feedback[0] = true;
    result = evaluate(swap, inputs, {true, false, false, false});
    TEST_ASSERT_EQUAL_UINT64(600, result.PumpsStatus[0].runTimeValue);

    clock.AdvanceOneCycle();
    result = evaluate(swap, inputs, {true, false, false, false});
    TEST_ASSERT_EQUAL_UINT64(700, result.PumpsStatus[0].runTimeValue);

    clock.AdvanceOneCycle();
    inputs.feedback[0] = false;
    result = evaluate(swap, inputs, {false, false, false, false});
    TEST_ASSERT_EQUAL_UINT64(700, result.PumpsStatus[0].runTimeValue);
}

// Verifies that start count advances once on each feedback rising edge, not
// on every evaluation while feedback remains active.
void test_start_count_increments_once_per_feedback_activation()
{
    FakeClock clock;
    auto persisted = makePersistency({0, 1000, 1500, 2000}, {7, 1, 2, 3});
    PumpSwap swap(&clock, 4, 10000, persisted);
    Inputs inputs;

    auto result = evaluate(swap, inputs, {false, false, false, false});
    TEST_ASSERT_EQUAL_UINT64(7, result.PumpsStatus[0].startCountValue);

    clock.AdvanceOneCycle();
    inputs.feedback[0] = true;
    result = evaluate(swap, inputs, {true, false, false, false});
    TEST_ASSERT_EQUAL_UINT64(8, result.PumpsStatus[0].startCountValue);

    clock.AdvanceOneCycle();
    result = evaluate(swap, inputs, {true, false, false, false});
    TEST_ASSERT_EQUAL_UINT64(8, result.PumpsStatus[0].startCountValue);

    clock.AdvanceOneCycle();
    inputs.feedback[0] = false;
    result = evaluate(swap, inputs, {false, false, false, false});
    TEST_ASSERT_EQUAL_UINT64(8, result.PumpsStatus[0].startCountValue);

    clock.AdvanceOneCycle();
    inputs.feedback[0] = true;
    result = evaluate(swap, inputs, {true, false, false, false});
    TEST_ASSERT_EQUAL_UINT64(9, result.PumpsStatus[0].startCountValue);
}

// Verifies that reducing the requested demand from two logical slots to one
// turns off the pump assigned to the slot that is no longer requested.
// Test valid
void test_reducing_demand_from_two_pumps_to_one_stops_the_excess_pump()
{
    FakeClock clock;
    auto persisted = makePersistency({0, 10, 20, 30});
    PumpSwap swap(&clock, 4, 10000, persisted);
    Inputs inputs;

    auto result = evaluate(swap, inputs, {true, false, true, false});
    TEST_ASSERT_EQUAL_UINT8(2, result.RequestedPumps);
    TEST_ASSERT_EQUAL_UINT8(2, result.RunningPumps);
    TEST_ASSERT_TRUE(result.PumpsStatus[0].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[1].output);
    TEST_ASSERT_TRUE(result.PumpsStatus[2].output);

    result = evaluate(swap, inputs, {false, false, true, false});
    TEST_ASSERT_EQUAL_UINT8(1, result.RequestedPumps);
    TEST_ASSERT_EQUAL_UINT8(1, result.RunningPumps);
    TEST_ASSERT_FALSE(result.PumpsStatus[0].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[1].output);
    TEST_ASSERT_TRUE(result.PumpsStatus[2].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[3].output);
}

// Verifies that increasing the requested demand from two logical slots to
// three starts the additional pump while keeping the first two running.
// Test valid
void test_increasing_demand_from_two_pumps_to_three_starts_another_pump()
{
    FakeClock clock;
    auto persisted = makePersistency({0, 10, 20, 30});
    PumpSwap swap(&clock, 4, 10000, persisted);
    Inputs inputs;

    auto result = evaluate(swap, inputs, {true, false, true, false});
    TEST_ASSERT_EQUAL_UINT8(2, result.RequestedPumps);
    TEST_ASSERT_EQUAL_UINT8(2, result.RunningPumps);
    TEST_ASSERT_TRUE(result.PumpsStatus[0].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[1].output);
    TEST_ASSERT_TRUE(result.PumpsStatus[2].output);

    result = evaluate(swap, inputs, {true, true, true, false});
    TEST_ASSERT_EQUAL_UINT8(3, result.RequestedPumps);
    TEST_ASSERT_EQUAL_UINT8(3, result.RunningPumps);
    TEST_ASSERT_TRUE(result.PumpsStatus[0].output);
    TEST_ASSERT_TRUE(result.PumpsStatus[1].output);
    TEST_ASSERT_TRUE(result.PumpsStatus[2].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[3].output);
}

// Verifies that a shorter logical demand list only controls the ranks it
// contains and leaves all remaining physical outputs off.
// Test valid
void test_short_logical_list_maps_only_provided_ranks()
{
    FakeClock clock;
    auto persisted = makePersistency({0, 10, 20, 30});
    PumpSwap swap(&clock, 4, 10000, persisted);
    Inputs inputs;

    const auto result = evaluate(swap, inputs, {false, true});

    TEST_ASSERT_EQUAL_UINT8(1, result.RequestedPumps);
    TEST_ASSERT_EQUAL_UINT8(1, result.RunningPumps);
    TEST_ASSERT_FALSE(result.PumpsStatus[0].output);
    TEST_ASSERT_TRUE(result.PumpsStatus[1].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[2].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[3].output);
}

// Verifies that logical values beyond the configured pump count are not
// mapped to a physical pump. The extra value is false so requested demand
// remains the count of valid active requests.
// Test valid
void test_oversized_logical_list_does_not_map_past_pump_count()
{
    FakeClock clock;
    auto persisted = makePersistency({0, 10});
    PumpSwap swap(&clock, 2, 10000, persisted);
    Inputs inputs;

    const auto result = evaluate(swap, inputs, {true, false, false});

    TEST_ASSERT_EQUAL_UINT8(1, result.RequestedPumps);
    TEST_ASSERT_EQUAL_UINT8(2, result.AvailablePumps);
    TEST_ASSERT_EQUAL_UINT8(1, result.RunningPumps);
    TEST_ASSERT_EQUAL_UINT32(2, result.PumpsStatus.size());
    TEST_ASSERT_TRUE(result.PumpsStatus[0].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[1].output);
}

// Verifies that changing the logical request to no active slots stops every
// pump that was previously commanded.
// Test valid
void test_reducing_demand_to_zero_stops_all_pumps()
{
    FakeClock clock;
    auto persisted = makePersistency({0, 10, 20, 30});
    PumpSwap swap(&clock, 4, 10000, persisted);
    Inputs inputs;

    auto result = evaluate(swap, inputs, {true, true, false, false});
    TEST_ASSERT_EQUAL_UINT8(2, result.RunningPumps);
    TEST_ASSERT_TRUE(result.PumpsStatus[0].output);
    TEST_ASSERT_TRUE(result.PumpsStatus[1].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[2].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[3].output);

    result = evaluate(swap, inputs, {false, false, false, false});
    TEST_ASSERT_EQUAL_UINT8(0, result.RequestedPumps);
    TEST_ASSERT_EQUAL_UINT8(0, result.RunningPumps);
    for (uint8_t i = 0; i < result.TotalPumps; ++i)
        TEST_ASSERT_FALSE(result.PumpsStatus[i].output);
}

// Verifies that an active pump entering an external fault is switched off,
// the other active pump stays on, and a healthy replacement is started so the
// requested number of pumps is maintained.
void test_active_fault_drops_output_then_uses_replacement()
{
    FakeClock clock;
    auto persisted = makePersistency({0, 10, 20, 30});
    PumpSwap swap(&clock, 4, 10000, persisted);
    Inputs inputs;
    inputs.feedback[0] = true;
    inputs.feedback[1] = true;

    auto result = evaluate(swap, inputs, {true, true, false, false});
    TEST_ASSERT_TRUE(result.PumpsStatus[0].output);
    TEST_ASSERT_TRUE(result.PumpsStatus[1].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[2].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[3].output);

    inputs.fault[0] = true;
    clock.AdvanceOneCycle();
    result = evaluate(swap, inputs, {true, true, false, false});
    TEST_ASSERT_FALSE(result.PumpsStatus[0].output);
    TEST_ASSERT_TRUE(result.PumpsStatus[1].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[2].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[3].output);
    TEST_ASSERT_EQUAL_UINT8(3, result.AvailablePumps);

    clock.AdvanceOneCycle();
    result = evaluate(swap, inputs, {true, true, false, false});
    TEST_ASSERT_FALSE(result.PumpsStatus[0].output);
    TEST_ASSERT_TRUE(result.PumpsStatus[1].output);
    TEST_ASSERT_TRUE(result.PumpsStatus[2].output);
    TEST_ASSERT_EQUAL_UINT8(2, result.RunningPumps);
}

// Verifies that clearing a fault on an idle pump restores its availability
// without changing the assignment of a pump that is already running.
// Test valid
void test_idle_pump_recovery_does_not_displace_running_pump()
{
    FakeClock clock;
    auto persisted = makePersistency({0, 100, 200, 300});
    PumpSwap swap(&clock, 4, 10000, persisted);
    Inputs inputs;
    inputs.feedback[0] = true;
    inputs.fault[3] = true;

    auto result = evaluate(swap, inputs, {true, false, false, false});
    TEST_ASSERT_TRUE(result.PumpsStatus[0].output);
    TEST_ASSERT_EQUAL_UINT8(3, result.AvailablePumps);

    for (int i = 0; i < 3; ++i)
    {
        clock.AdvanceOneCycle();
        result = evaluate(swap, inputs, {true, false, false, false});
        TEST_ASSERT_TRUE(result.PumpsStatus[0].output);
        TEST_ASSERT_FALSE(result.PumpsStatus[1].output);
        TEST_ASSERT_FALSE(result.PumpsStatus[2].output);
        TEST_ASSERT_FALSE(result.PumpsStatus[3].output);
    }

    inputs.fault[3] = false;

    clock.AdvanceOneCycle();
    result = evaluate(swap, inputs, {true, false, false, false});
    TEST_ASSERT_EQUAL_UINT8(4, result.AvailablePumps);
    TEST_ASSERT_TRUE(result.PumpsStatus[0].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[1].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[2].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[3].output);

    clock.AdvanceOneCycle();
    result = evaluate(swap, inputs, {true, false, false, false});
    TEST_ASSERT_TRUE(result.PumpsStatus[0].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[1].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[2].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[3].output);
}

// Verifies that a demand for the fourth logical rank is not reassigned to
// another pump when the pump assigned to that rank is unavailable.
// Test valid
void test_faulted_fourth_rank_does_not_serve_fourth_logical_demand()
{
    FakeClock clock;
    auto persisted = makePersistency({0, 10, 20, 30});
    PumpSwap swap(&clock, 4, 10000, persisted);
    Inputs inputs;
    inputs.fault[3] = true;

    auto result = evaluate(swap, inputs, {false, false, false, false});
    TEST_ASSERT_EQUAL_UINT8(3, result.AvailablePumps);

    clock.AdvanceOneCycle();
    result = evaluate(swap, inputs, {false, false, false, true});
    TEST_ASSERT_EQUAL_UINT8(1, result.RequestedPumps);
    TEST_ASSERT_EQUAL_UINT8(3, result.AvailablePumps);

    clock.AdvanceOneCycle();
    result = evaluate(swap, inputs, {false, false, false, true});

    TEST_ASSERT_EQUAL_UINT8(0, result.RunningPumps);
    TEST_ASSERT_FALSE(result.PumpsStatus[0].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[1].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[2].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[3].output);
}

// Verifies that an explicit reevaluation updates pump priorities from runtime
// values while leaving the currently running pump on for that evaluation;
// the next evaluation then uses the updated priority order.
// Test valid
void test_manual_reevaluation_reorders_by_runtime()
{
    FakeClock clock;
    auto persisted = makePersistency({0, 250, 400, 500});
    PumpSwap swap(&clock, 4, 10000, persisted);
    Inputs inputs;
    inputs.feedback[0] = true;

    auto result = evaluate(swap, inputs, {true, false, false, false}, false);
    TEST_ASSERT_TRUE(result.PumpsStatus[0].output);

    clock.AdvanceOneCycle();
    result = evaluate(swap, inputs, {true, false, false, false}, false);
    TEST_ASSERT_TRUE(result.PumpsStatus[0].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[1].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[2].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[3].output);

    clock.AdvanceOneCycle();
    result = evaluate(swap, inputs, {true, false, false, false}, true);
    TEST_ASSERT_TRUE(result.PumpsStatus[0].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[1].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[2].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[3].output);

    // The second pump must be running because of it's lowest running time at the reevaluation
    clock.AdvanceOneCycle();
    result = evaluate(swap, inputs, {true, false, false, false}, false);
    TEST_ASSERT_FALSE(result.PumpsStatus[0].output);
    TEST_ASSERT_TRUE(result.PumpsStatus[1].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[2].output);
    TEST_ASSERT_FALSE(result.PumpsStatus[3].output);
}

// Verifies both capacity shortfall states: insufficient capacity when some
// pumps remain available, and critical capacity when every pump is faulted.
void test_capacity_state_insufficient_and_critical()
{
    Inputs inputs;
    FakeClock insufficientClock;
    auto persisted = makePersistency({0, 10, 20, 30});
    PumpSwap insufficientSwap(&insufficientClock, 4, 10000, persisted);
    inputs.fault[3] = true;

    auto insufficient = evaluate(insufficientSwap, inputs, {true, true, true, true});
    TEST_ASSERT_EQUAL_UINT8(4, insufficient.RequestedPumps);
    TEST_ASSERT_EQUAL_UINT8(3, insufficient.AvailablePumps);
    TEST_ASSERT_EQUAL_UINT8(3, insufficient.RunningPumps);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(enumCapacityState::Insufficient), static_cast<int>(insufficient.CapacityState));

    FakeClock criticalClock;
    auto criticalPersisted = makePersistency({0, 10, 20, 30});
    PumpSwap criticalSwap(&criticalClock, 4, 10000, criticalPersisted);
    inputs.fault = {true, true, true, true};

    const auto critical = evaluate(criticalSwap, inputs, {true, true, false, false});
    TEST_ASSERT_EQUAL_UINT8(2, critical.RequestedPumps);
    TEST_ASSERT_EQUAL_UINT8(0, critical.AvailablePumps);
    TEST_ASSERT_EQUAL_UINT8(0, critical.RunningPumps);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(enumCapacityState::Critical), static_cast<int>(critical.CapacityState));
}

// Verifies that the capacity is reported as degraded when one pump is
// unavailable but the active request is still served.
void test_capacity_state_degraded_when_demand_is_met()
{
    FakeClock clock;
    auto persisted = makePersistency({0, 10, 20, 30});
    PumpSwap swap(&clock, 4, 10000, persisted);
    Inputs inputs;
    inputs.fault[3] = true;

    const auto result = evaluate(swap, inputs, {true, false, false, false});

    TEST_ASSERT_EQUAL_UINT8(1, result.RequestedPumps);
    TEST_ASSERT_EQUAL_UINT8(3, result.AvailablePumps);
    TEST_ASSERT_EQUAL_UINT8(1, result.RunningPumps);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(enumCapacityState::Degraded), static_cast<int>(result.CapacityState));
}

// Verifies that valid serialized pump data can be loaded and read back
// unchanged, and that payloads with invalid sizes do not overwrite it.
void test_persistence_round_trip_and_invalid_size_is_ignored()
{
    FakeClock clock;
    auto persisted = makePersistency({11, 22, 33, 44}, {1, 2, 3, 4});
    PumpSwap swap(&clock, 4, 10000, persisted);

    std::vector<uint8_t> bytes;
    swap.GetBytesFromData(bytes);
    TEST_ASSERT_EQUAL_UINT32(PumpSwap::GetSerializedSize(4), bytes.size());

    std::vector<uint8_t> replacement(bytes.size(), 0);
    for (size_t i = 0; i < 4; ++i)
    {
        const PumpSwapPersistencyValue value{.runTime = 100 + i, .startCount = 10 + i};
        std::memcpy(replacement.data() + i * sizeof(value), &value, sizeof(value));
    }
    swap.SetDataFromBytes(replacement);
    const auto validReplacement = replacement;

    std::vector<uint8_t> roundTrip;
    swap.GetBytesFromData(roundTrip);
    assertBytesEqual(validReplacement, roundTrip);

    replacement.pop_back();
    swap.SetDataFromBytes(replacement);
    roundTrip.clear();
    swap.GetBytesFromData(roundTrip);
    assertBytesEqual(validReplacement, roundTrip);

    replacement = validReplacement;
    replacement.push_back(0xAA);
    swap.SetDataFromBytes(replacement);
    roundTrip.clear();
    swap.GetBytesFromData(roundTrip);
    assertBytesEqual(validReplacement, roundTrip);
}

// Verifies that resetting runtimes and start counts is immediately reflected
// in the serialized persistence snapshot without requiring another Evaluate().
// Test valid
void test_reset_is_immediately_visible_in_persisted_snapshot()
{
    FakeClock clock;
    auto persisted = makePersistency({11, 22, 33, 44}, {1, 2, 3, 4});
    PumpSwap swap(&clock, 4, 10000, persisted);
    Inputs inputs;
    inputs.feedback[0] = true;

    auto result = evaluate(swap, inputs, {true, false, false, false});

    swap.ResetAllRuntimes();
    swap.ResetAllStartCounts();

    clock.AdvanceOneCycle();
    result = evaluate(swap, inputs, {true, false, false, false});

    std::vector<uint8_t> bytes;
    swap.GetBytesFromData(bytes);
    TEST_ASSERT_EQUAL_UINT32(PumpSwap::GetSerializedSize(4), bytes.size());

    std::array<uint64_t, 4> runTimes{100, 0, 0, 0};
    std::array<uint64_t, 4> startCount{0, 0, 0, 0};

    for (size_t i = 0; i < 4; ++i)
    {
        PumpSwapPersistencyValue value{};
        std::memcpy(&value, bytes.data() + i * sizeof(value), sizeof(value));
        TEST_ASSERT_EQUAL_UINT64(runTimes[i], value.runTime);
        TEST_ASSERT_EQUAL_UINT64(startCount[i], value.startCount);
    }
}
