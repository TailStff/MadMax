#include <unity.h>

void test_initial_priority_uses_lowest_runtime();
void test_runtime_increments_only_while_feedback_is_active();
void test_start_count_increments_once_per_feedback_activation();
void test_reducing_demand_from_two_pumps_to_one_stops_the_excess_pump();
void test_increasing_demand_from_two_pumps_to_three_starts_another_pump();
void test_short_logical_list_maps_only_provided_ranks();
void test_oversized_logical_list_does_not_map_past_pump_count();
void test_reducing_demand_to_zero_stops_all_pumps();
void test_active_fault_drops_output_then_uses_replacement();
void test_idle_pump_recovery_does_not_displace_running_pump();
void test_faulted_fourth_rank_does_not_serve_fourth_logical_demand();
void test_manual_reevaluation_reorders_by_runtime();
void test_capacity_state_insufficient_and_critical();
void test_capacity_state_degraded_when_demand_is_met();
void test_persistence_round_trip_and_invalid_size_is_ignored();
void test_reset_is_immediately_visible_in_persisted_snapshot();

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_initial_priority_uses_lowest_runtime);
    RUN_TEST(test_runtime_increments_only_while_feedback_is_active);
    RUN_TEST(test_start_count_increments_once_per_feedback_activation);
    RUN_TEST(test_reducing_demand_from_two_pumps_to_one_stops_the_excess_pump);
    RUN_TEST(test_increasing_demand_from_two_pumps_to_three_starts_another_pump);
    RUN_TEST(test_short_logical_list_maps_only_provided_ranks);
    RUN_TEST(test_oversized_logical_list_does_not_map_past_pump_count);
    RUN_TEST(test_reducing_demand_to_zero_stops_all_pumps);
    RUN_TEST(test_active_fault_drops_output_then_uses_replacement);
    RUN_TEST(test_idle_pump_recovery_does_not_displace_running_pump);
    RUN_TEST(test_faulted_fourth_rank_does_not_serve_fourth_logical_demand);
    RUN_TEST(test_manual_reevaluation_reorders_by_runtime);
    RUN_TEST(test_capacity_state_insufficient_and_critical);
    RUN_TEST(test_capacity_state_degraded_when_demand_is_met);
    RUN_TEST(test_persistence_round_trip_and_invalid_size_is_ignored);
    RUN_TEST(test_reset_is_immediately_visible_in_persisted_snapshot);
    return UNITY_END();
}
