#include "logview_model_test_support.hpp"

int main() {
    suite_cli_options();
    suite_vocabulary();
    suite_app_registry();
    suite_record_ring();
    suite_filter();
    suite_find();
    suite_time();
    suite_time_base();
    suite_colors();
    suite_minimap();
    suite_export_import();
    suite_config();
    suite_resource_guard();
    suite_model();
    suite_views();
    suite_paused_views();
    suite_view_config_defaults();
    suite_snapshot_budget();
    suite_all_reopen();
    suite_clone_options();
    suite_navigation_queries();
    suite_navigation_actions();
    suite_scale();
    suite_allocation();
    suite_memory_budget();
    suite_import_session();
    suite_thread_spec();
    suite_cli_parser();
    suite_creation_and_views();
    suite_no_focus_and_tick();
    suite_filter_find_export_gaps();
    nexigen::logview::tests::test_pane_list(g_checks, g_failures);
    std::printf("total: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
