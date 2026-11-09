// Partial Xbox parser/FEAST fields; each offset has a T18 instruction witness.
#pragma once
#include "DataObjects.h"
#include "ResourceManager.h"
namespace pvz::xbox {
struct XMLParser {
  EncodingParser encoding;
  DataString filename;
  DataString error;
  rex::be<int32_t> line;
  uint8_t failed;
  uint8_t flag_65;
  uint8_t unknown_66[2];
  DataString text;
};
struct XMLElement {
  rex::be<int32_t> kind;
  DataString section;
  DataString value;
  DataString encoded_value;
  DataString instruction;
  ResourceMap attributes;
  ResourceMap encoded_attributes;
  DataString field_B4;
  DataString field_D0;
};
struct DescParser {
  EncodingParser encoding;
  rex::be<int32_t> line;
  DataString error;
  rex::be<uint32_t> first_line;
  DataString text;
  ResourceMap values;
};
struct PropertiesParser {
  GuestPtr vtable;
  GuestPtr app;
  GuestPtr parser;
  DataString error;
  uint8_t failed;
};
struct CfgCompiler {
  GuestPtr vtable;
  GuestPtr machine;
  DataString error;
  GuestPtr compiled;
};
struct FeastException {
  GuestPtr vtable;
  DataString text;
};
struct CfgMachine {
  GuestPtr vtable;
  GuestPtr compiler;
  DataVector frames;
  uint8_t flag_20;
  uint8_t unknown_21[3];
  ResourceMap values;
  GuestPtr entry;
  GuestPtr current;
  DataVector temporaries;
};
struct CfgFrame {
  uint8_t unknown_0[0x24];
  DataVector locals;
  uint8_t unknown_3C[4];
  rex::be<uint32_t> instruction;
};
struct CfgValue {
  rex::be<int32_t> kind;
  uint8_t unknown_4[0xC];
  DataString text;
  uint8_t unknown_2C[4];
};
static_assert(offsetof(XMLParser, encoding) == 0);
static_assert(offsetof(XMLParser, filename) == 0x28);
static_assert(offsetof(XMLParser, error) == 0x44);
static_assert(offsetof(XMLParser, line) == 0x60);
static_assert(offsetof(XMLParser, failed) == 0x64);
static_assert(offsetof(XMLParser, flag_65) == 0x65);
static_assert(offsetof(XMLParser, text) == 0x68);
static_assert(sizeof(XMLParser) == 0x84);
static_assert(offsetof(XMLElement, kind) == 0);
static_assert(offsetof(XMLElement, section) == 4);
static_assert(offsetof(XMLElement, value) == 0x20);
static_assert(offsetof(XMLElement, encoded_value) == 0x3C);
static_assert(offsetof(XMLElement, instruction) == 0x58);
static_assert(offsetof(XMLElement, attributes) == 0x74);
static_assert(offsetof(XMLElement, encoded_attributes) == 0x94);
static_assert(offsetof(XMLElement, field_B4) == 0xB4);
static_assert(offsetof(XMLElement, field_D0) == 0xD0);
static_assert(sizeof(XMLElement) == 0xEC);
static_assert(offsetof(DescParser, encoding) == 0);
static_assert(offsetof(DescParser, line) == 0x28);
static_assert(offsetof(DescParser, error) == 0x2C);
static_assert(offsetof(DescParser, text) == 0x4C);
static_assert(offsetof(DescParser, first_line) == 0x48);
static_assert(offsetof(DescParser, values) == 0x68);
static_assert(sizeof(DescParser) == 0x88);
static_assert(offsetof(PropertiesParser, vtable) == 0);
static_assert(offsetof(PropertiesParser, app) == 4);
static_assert(offsetof(PropertiesParser, parser) == 8);
static_assert(offsetof(PropertiesParser, error) == 0xC);
static_assert(offsetof(PropertiesParser, failed) == 0x28);
static_assert(sizeof(PropertiesParser) == 0x2C);
static_assert(offsetof(CfgCompiler, vtable) == 0);
static_assert(offsetof(CfgCompiler, machine) == 4);
static_assert(offsetof(CfgCompiler, error) == 8);
static_assert(offsetof(CfgCompiler, compiled) == 0x24);
static_assert(sizeof(CfgCompiler) == 0x28);
static_assert(offsetof(FeastException, vtable) == 0);
static_assert(offsetof(FeastException, text) == 4);
static_assert(sizeof(FeastException) == 0x20);
static_assert(offsetof(CfgMachine, vtable) == 0);
static_assert(offsetof(CfgMachine, compiler) == 4);
static_assert(offsetof(CfgMachine, frames) == 8);
static_assert(offsetof(CfgMachine, flag_20) == 0x20);
static_assert(offsetof(CfgMachine, values) == 0x24);
static_assert(offsetof(CfgMachine, entry) == 0x44);
static_assert(offsetof(CfgMachine, current) == 0x48);
static_assert(offsetof(CfgMachine, temporaries) == 0x4C);
static_assert(sizeof(CfgMachine) == 0x64);
static_assert(offsetof(CfgFrame, locals) == 0x24);
static_assert(offsetof(CfgFrame, instruction) == 0x40);
static_assert(sizeof(CfgFrame) == 0x44);
static_assert(offsetof(CfgValue, kind) == 0);
static_assert(offsetof(CfgValue, text) == 0x10);
static_assert(sizeof(CfgValue) == 0x30);
} // namespace pvz::xbox
