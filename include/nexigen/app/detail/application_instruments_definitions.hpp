/// @file
/// @brief Optional instrument definitions support for `Application<Policy>`.
///
/// A custom policy that uses `counter`, `gauge` or `histogram` includes this
/// header after `nexigen/app/detail/application_impl_definitions.hpp`. It
/// defines the `Application<Policy>` instrument facade members, the
/// `ApplicationImpl` forwarding members and the state's lazy meter and
/// instrument creation bodies with the concrete metric instrument headers.
///
/// @note COM-only and installed as definitions support, not public API.
/// @note Spec `app/compile-surface`, requirement "The application runtime body
///       separates declaration and optional definitions".
#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include <nexigen/app/application.hpp>
#include <nexigen/app/detail/application_impl.hpp>
#include <nexigen/app/detail/application_impl_state.hpp>
#include <nexigen/metrics/counter.hpp>
#include <nexigen/metrics/explicit_histogram.hpp>
#include <nexigen/metrics/gauge.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>

namespace nexigen::app::detail {

template <class Policy> bool ApplicationImplState<Policy>::ensure_meter() noexcept {
    if (meter_ != nullptr) {
        return true;
    }
    auto meter = infra_->meter(app_name_, "1.0");
    if (!meter) {
        record_failure("meter", core::to_string(meter.error()));
        return false;
    }
    meter_ = *meter;
    return true;
}

template <class Policy>
typename Application<Policy>::Counter*
ApplicationImplState<Policy>::counter(std::string_view name, std::string_view unit) noexcept {
    if (!ensure_meter()) {
        return nullptr;
    }
    auto created = meter_->template create_counter<metrics::ConcurrencyPolicy::MultiThreaded,
                                                   metrics::AccessPolicy::Readable,
                                                   metrics::ResetPolicy::ResetOnRead>(name, unit);
    if (!created) {
        record_failure(name, core::to_string(created.error()));
        return nullptr;
    }
    return *created;
}

template <class Policy>
typename Application<Policy>::Gauge*
ApplicationImplState<Policy>::gauge(std::string_view name, std::string_view unit) noexcept {
    if (!ensure_meter()) {
        return nullptr;
    }
    auto created =
        meter_->template create_gauge<std::int64_t, metrics::ConcurrencyPolicy::MultiThreaded,
                                      metrics::AccessPolicy::Readable,
                                      metrics::ResetPolicy::ResetOnRead>(name, unit);
    if (!created) {
        record_failure(name, core::to_string(created.error()));
        return nullptr;
    }
    return *created;
}

template <class Policy>
typename Application<Policy>::Histogram*
ApplicationImplState<Policy>::histogram(std::string_view name, std::span<const double> bounds,
                                        std::string_view unit) noexcept {
    if (!ensure_meter()) {
        return nullptr;
    }
    auto created =
        meter_->template create_explicit_histogram<metrics::ConcurrencyPolicy::MultiThreaded,
                                                   metrics::AccessPolicy::Readable,
                                                   metrics::ResetPolicy::ResetOnRead>(name, bounds,
                                                                                      unit);
    if (!created) {
        record_failure(name, core::to_string(created.error()));
        return nullptr;
    }
    return *created;
}

template <class Policy>
typename Application<Policy>::Counter*
ApplicationImpl<Policy>::counter(std::string_view name, std::string_view unit) noexcept {
    return state_->counter(name, unit);
}

template <class Policy>
typename Application<Policy>::Gauge*
ApplicationImpl<Policy>::gauge(std::string_view name, std::string_view unit) noexcept {
    return state_->gauge(name, unit);
}

template <class Policy>
typename Application<Policy>::Histogram*
ApplicationImpl<Policy>::histogram(std::string_view name, std::span<const double> bounds,
                                   std::string_view unit) noexcept {
    return state_->histogram(name, bounds, unit);
}

template <class Policy> bool ApplicationImpl<Policy>::ensure_meter() noexcept {
    return state_->ensure_meter();
}

} // namespace nexigen::app::detail

namespace nexigen::app {

template <class Policy>
typename Application<Policy>::Counter*
Application<Policy>::counter(std::string_view name, std::string_view unit) noexcept {
    return impl_ ? impl_->counter(name, unit) : nullptr;
}

template <class Policy>
typename Application<Policy>::Gauge* Application<Policy>::gauge(std::string_view name,
                                                                std::string_view unit) noexcept {
    return impl_ ? impl_->gauge(name, unit) : nullptr;
}

template <class Policy>
typename Application<Policy>::Histogram*
Application<Policy>::histogram(std::string_view name, std::span<const double> bounds,
                               std::string_view unit) noexcept {
    return impl_ ? impl_->histogram(name, bounds, unit) : nullptr;
}

} // namespace nexigen::app
