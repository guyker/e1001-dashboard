#include <unity.h>

#include "core/navigation.hpp"

namespace {

void rapid_switches_restart_the_linger_for_the_current_page() {
    core::NavigationLinger linger;
    linger.begin(1000);
    linger.begin(3500);
    TEST_ASSERT_TRUE(linger.waiting(4000));
    TEST_ASSERT_FALSE(linger.ready(6499));
    TEST_ASSERT_TRUE(linger.ready(6500));
    linger.cancel();
    TEST_ASSERT_FALSE(linger.ready(6501));
}

void refresh_or_status_cancels_linger_even_across_millis_rollover() {
    core::NavigationLinger linger;
    linger.begin(UINT32_MAX - 999);
    TEST_ASSERT_TRUE(linger.waiting(1999));
    TEST_ASSERT_TRUE(linger.ready(2000));
    linger.cancel();
    TEST_ASSERT_FALSE(linger.waiting(2000));
    TEST_ASSERT_FALSE(linger.ready(2000));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(rapid_switches_restart_the_linger_for_the_current_page);
    RUN_TEST(refresh_or_status_cancels_linger_even_across_millis_rollover);
    return UNITY_END();
}
