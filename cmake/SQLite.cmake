# Language VM is independent of database drivers; SQLite is the P0 driver.
# Use the vcpkg package when present. The standalone runtime can use system SQLite.
find_package(unofficial-sqlite3 CONFIG QUIET)
if(TARGET unofficial::sqlite3::sqlite3)
    set(INDIGO_SQLITE_TARGET unofficial::sqlite3::sqlite3)
else()
    find_package(SQLite3 QUIET)
    if(TARGET SQLite3::SQLite3)
        set(INDIGO_SQLITE_TARGET SQLite3::SQLite3)
    elseif(TARGET SQLite::SQLite3)
        set(INDIGO_SQLITE_TARGET SQLite::SQLite3)
    elseif(WIN32)
        # winsqlite3.h / winsqlite3.lib ship with supported Windows SDKs.
        # This avoids requiring a third-party SQLite package on Windows.
        find_library(INDIGO_WINSQLITE_LIBRARY NAMES winsqlite3)
        find_path(INDIGO_WINSQLITE_INCLUDE_DIR NAMES winsqlite3.h PATH_SUFFIXES winsqlite)
        if(INDIGO_WINSQLITE_LIBRARY AND INDIGO_WINSQLITE_INCLUDE_DIR)
            set(INDIGO_SQLITE_TARGET "${INDIGO_WINSQLITE_LIBRARY}")
            set(INDIGO_USE_WINSQLITE3 ON)
        endif()
    endif()
endif()
if(NOT INDIGO_SQLITE_TARGET)
    message(FATAL_ERROR "Indigo Runtime requires SQLite3. Install SQLite3 dev package (Linux), vcpkg sqlite3, or Windows SDK WinSQLite3.")
endif()

