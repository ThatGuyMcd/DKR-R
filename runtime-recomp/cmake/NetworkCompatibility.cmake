# The directory, invitations and peer manifests share one checked-in release.
# A normal variable shadows any -D value from an old or reused build tree.
function(dkr_read_network_compatibility path)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
    file(STRINGS "${path}" release LIMIT_COUNT 1 LIMIT_INPUT 48)
    # STRINGS skips non-printable bytes. Require exactly the parsed line and an
    # optional LF or CRLF. The 192-byte build fingerprint uses 147 other bytes.
    file(READ "${path}" contents LIMIT 48 HEX)
    string(HEX "${release}" encoded)
    string(LENGTH "${release}" length)
    set(number "(0|[1-9][0-9]*)")
    if(
        length GREATER 45
        OR NOT release MATCHES "^${number}[.]${number}[.]${number}$"
        OR NOT contents MATCHES "^${encoded}(0d0a|0a)?$"
    )
        message(FATAL_ERROR "NETWORK_COMPATIBILITY must contain one major.minor.patch value of at most 45 bytes")
    endif()
    set(DKR_NETWORK_RELEASE_VERSION "${release}" PARENT_SCOPE)
endfunction()
