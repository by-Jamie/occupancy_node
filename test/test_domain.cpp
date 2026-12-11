#include <gtest/gtest.h>
#include "domain_checks.hpp"


/* Counter tests */

TEST(CounterFusion, WeightedFusion){
  EXPECT_NO_THROW(domain_checks::weightedFusion());
}

TEST(CounterFusion, IndividualCounters){
  EXPECT_NO_THROW(domain_checks::individualCounters());
}



/* Building state tests */

TEST(BuildingState, StateBoundaries){
  EXPECT_NO_THROW(domain_checks::stateBoundaries());
}

TEST(BuildingState, Evacuation){
  EXPECT_NO_THROW(domain_checks::evacuation());
}

TEST(BuildingState, EarlyClearAndFractionalRate){
  EXPECT_NO_THROW(domain_checks::earlyClearAndFractionalRate());
}

TEST(BuildingState, Lockdown){
  EXPECT_NO_THROW(domain_checks::lockdown());
}

TEST(BuildingState, EmptyFire){
  EXPECT_NO_THROW(domain_checks::emptyFire());
}



/* Validation tests */

TEST(DomainValidation, InvalidConfiguration){
  EXPECT_NO_THROW(domain_checks::invalidConfiguration());
}

TEST(DomainValidation, LargeReadings){
  EXPECT_NO_THROW(domain_checks::largeReadings());
}