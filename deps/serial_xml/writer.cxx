module;
#ifdef __clang__
#include <deque>
#include <forward_list>
#include <meta>
#include <valarray>
#endif
#if __has_include(<simd>)
#include <simd>
#endif

module annotest:xml_writer;
import std;
import :logger;

#include "serial_xml/formatting.inc"
#include "serial_xml/reflection.inc"
#include "serial_xml/metadata.inc"
#include "serial_xml/escaping.inc"
#include "serial_xml/attributes.inc"
#include "serial_xml/containers.inc"
#include "serial_xml/writer.inc"
