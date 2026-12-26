
# Several executables share one output folder, and Windows refuses to write a file that another copy still has open.

file(LOCK "${LOCKFILE}" GUARD PROCESS)

foreach(LIBDIR ${LIBDIRS})
	if(IS_DIRECTORY "${LIBDIR}")
		file(COPY "${LIBDIR}/./" DESTINATION "${DESTDIR}" FILES_MATCHING PATTERN *.dll)
		file(COPY "${LIBDIR}/./" DESTINATION "${DESTDIR}" FILES_MATCHING PATTERN *.dylib)
		file(COPY "${LIBDIR}/./" DESTINATION "${DESTDIR}" FILES_MATCHING PATTERN *.so)
		file(COPY "${LIBDIR}/./" DESTINATION "${DESTDIR}" FILES_MATCHING PATTERN *.so.*)
		file(COPY "${LIBDIR}/./" DESTINATION "${DESTDIR}" FILES_MATCHING PATTERN *.so.*.*.*)
		file(COPY "${LIBDIR}/./" DESTINATION "${DESTDIR}" FILES_MATCHING PATTERN *.pdb)
		file(COPY "${LIBDIR}/./" DESTINATION "${DESTDIR}" FILES_MATCHING PATTERN LICENSE*)
	endif()
endforeach()

