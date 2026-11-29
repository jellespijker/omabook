# Crash and error reports (#13, ADR 0017). ON compiles the reporter, which does
# nothing in a build with no address to send to; OFF compiles none of it.
option(OMABOOK_REPORTS "Build crash and error reporting, which needs an address to send anything" ON)

# The address and what the reports are filed under are a release's to give:
# SENTRY_DSN and its kin are read from the environment only when
# OMABOOK_RELEASE=1 says this is one, so that nobody's own SENTRY_DSN, set for
# some other project, is built in.
foreach(name DSN ENVIRONMENT RELEASE)
  set(given "")
  if("$ENV{OMABOOK_RELEASE}" STREQUAL "1")
    set(given "$ENV{SENTRY_${name}}")
  endif()
  set(OMABOOK_SENTRY_${name} "${given}" CACHE STRING "Crash reports: SENTRY_${name}, built in")
endforeach()

# The reports' views, compiled in with the others where there are reports.
set(omabook_reports_resources "")
if(OMABOOK_REPORTS)
  set(omabook_reports_resources ${CMAKE_SOURCE_DIR}/src/reports.qrc)
  add_compile_definitions(OMABOOK_REPORTS)
  # A report of a logged error says which line of the program said it, which Qt
  # leaves out of a release build unless asked.
  add_compile_definitions(QT_MESSAGELOGCONTEXT)
  # Every part of the program has the build id a crash's stack is read by.
  add_link_options(-Wl,--build-id=sha1)
  # One file reads them, so a new address builds no more than it.
  foreach(name DSN ENVIRONMENT RELEASE)
    set_property(SOURCE src/reportconfig.cpp APPEND PROPERTY COMPILE_DEFINITIONS
      "OMABOOK_SENTRY_${name}=\"${OMABOOK_SENTRY_${name}}\"")
  endforeach()
else()
  list(FILTER omabook_sources EXCLUDE REGEX "/src/(report|crash)[a-z]*\\.(cpp|h)$")
  # But for what main() calls, which then does nothing.
  list(APPEND omabook_sources ${CMAKE_SOURCE_DIR}/src/reportsetup.cpp ${CMAKE_SOURCE_DIR}/src/reportsetup.h)
endif()

# A release's debug symbols (#19): line information in what is compiled, which
# packaging/release/split-symbols keeps aside before the package is stripped.
# The suites are linked without it, or two hundred of them would take gigabytes.
if(OMABOOK_REPORTS AND "$ENV{OMABOOK_DEBUG_SYMBOLS}" STREQUAL "1")
  add_compile_options(-g1)
  add_link_options("$<$<NOT:$<STREQUAL:$<TARGET_PROPERTY:NAME>,omabook>>:-Wl,--strip-debug>")
endif()

# A program that exports its functions' names keeps them when it is stripped,
# so that a crash's report can say them in a build whose debug symbols Sentry
# never got (#327, src/crashnames.h).
function(omabook_export_names target)
  if(OMABOOK_REPORTS)
    set_property(TARGET ${target} PROPERTY ENABLE_EXPORTS ON)
  endif()
endfunction()

# The suites of what a build without reports doesn't have are left out of it.
function(omabook_reports_suites suites)
  if(NOT OMABOOK_REPORTS)
    list(FILTER ${suites} EXCLUDE REGEX "^(report|crash)")
    set(${suites} "${${suites}}" PARENT_SCOPE)
  endif()
endfunction()
