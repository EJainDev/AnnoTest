export module annotest:contracts;

import std;

export namespace annotest {
inline bool contract_violation_occurred = false;
#if ANNOTEST_HAS_CONTRACTS
inline std::atomic<void (*)(const std::contracts::contract_violation&)> custom_handler{nullptr};
#endif
}  // namespace annotest
