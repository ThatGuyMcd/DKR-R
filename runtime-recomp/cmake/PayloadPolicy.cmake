# Single- or dual-revision CPU payload selection.
#
# A generated build normally links both retail US revisions: v1.0 (77)
# compiles as the primary symbol set and Rev A/v1.1 (80) is renamed dkr_v80_*
# by RevisionSymbolMap.cmake, so one executable accepts either ROM.
#
# DKR_PRIMARY_REVISION names one revision to compile as the primary payload
# instead. The other revision's payload is not linked, and RegisterGame reports
# "The selected ROM revision has no linked CPU payload." for a ROM this build
# does not contain. The Switch port sets 80 because only the Rev A dump is
# required there; desktop presets leave it empty and keep both revisions.
function(dkr_validate_payload_selection)
    if(NOT DKR_RUNTIME_BUILD_GENERATED)
        return()
    endif()
    if(NOT "${DKR_PRIMARY_REVISION}" STREQUAL "" AND NOT "${DKR_PRIMARY_REVISION}" STREQUAL "77"
       AND NOT "${DKR_PRIMARY_REVISION}" STREQUAL "80")
        message(
            FATAL_ERROR
            "DKR_PRIMARY_REVISION must be empty, 77 or 80; got '${DKR_PRIMARY_REVISION}'."
        )
    endif()

    if(NOT "${DKR_PRIMARY_REVISION}" STREQUAL "")
        if("${DKR_GENERATED_SOURCE_V${DKR_PRIMARY_REVISION}}" STREQUAL "")
            message(
                FATAL_ERROR
                "DKR_PRIMARY_REVISION=${DKR_PRIMARY_REVISION} requires "
                "DKR_GENERATED_SOURCE_V${DKR_PRIMARY_REVISION} to name its generated CPU source "
                "directory."
            )
        endif()
        return()
    endif()

    if("${DKR_GENERATED_SOURCE_V77}" STREQUAL "")
        message(
            FATAL_ERROR
            "DKR_GENERATED_SOURCE_V77 must name the generated US v1.0 CPU source "
            "directory, or set DKR_PRIMARY_REVISION=80 to build that revision only."
        )
    endif()
    if("${DKR_GENERATED_SOURCE_V80}" STREQUAL "")
        message(
            FATAL_ERROR
            "DKR_GENERATED_SOURCE_V80 must name the generated US Rev A/v1.1 CPU "
            "source directory, or set DKR_PRIMARY_REVISION to build one revision "
            "only."
        )
    endif()
    get_filename_component(dkr_policy_v77 "${DKR_GENERATED_SOURCE_V77}" ABSOLUTE)
    get_filename_component(dkr_policy_v80 "${DKR_GENERATED_SOURCE_V80}" ABSOLUTE)
    if(dkr_policy_v77 STREQUAL dkr_policy_v80)
        message(
            FATAL_ERROR
            "The v1.0 and Rev A CPU payloads must come from different generated "
            "source directories; protected generated output is never rewritten."
        )
    endif()
endfunction()
