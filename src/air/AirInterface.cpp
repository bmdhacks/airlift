#include "air/AirInterface.h"

#include "llvm/IR/Constants.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Metadata.h"
#include "llvm/IR/Module.h"

using namespace llvm;

namespace airlift {

namespace {

// Operand accessors with the right LLVM metadata casts.
StringRef mdStr(const MDOperand &op) {
  if (auto *s = dyn_cast<MDString>(op.get()))
    return s->getString();
  return {};
}
bool isMdStr(const MDOperand &op) { return isa_and_nonnull<MDString>(op.get()); }

bool mdInt(const MDOperand &op, uint64_t &out) {
  if (auto *ci = mdconst::dyn_extract_or_null<ConstantInt>(op)) {
    out = ci->getZExtValue();
    return true;
  }
  return false;
}

// Parse the trailing integer in a "user(TEXCOORD0)" string.
int parseUserIndex(StringRef s) {
  size_t end = s.find(')');
  if (end == StringRef::npos)
    end = s.size();
  size_t i = end;
  while (i > 0 && s[i - 1] >= '0' && s[i - 1] <= '9')
    --i;
  if (i == end)
    return -1;
  int v = 0;
  for (size_t k = i; k < end; ++k)
    v = v * 10 + (s[k] - '0');
  return v;
}

Role roleFromString(StringRef r) {
  if (r == "air.render_target")
    return Role::RenderTarget;
  if (r == "air.position")
    return Role::Position;
  if (r == "air.depth")
    return Role::Depth;
  if (r == "air.vertex_id")
    return Role::VertexId;
  if (r == "air.fragment_input")
    return Role::FragmentInput;
  if (r == "air.vertex_input")
    return Role::VertexInput;
  if (r == "air.vertex_output")
    return Role::VertexOutput;
  if (r == "air.buffer")
    return Role::Buffer;
  if (r == "air.texture")
    return Role::Texture;
  if (r == "air.sampler")
    return Role::Sampler;
  return Role::Unknown;
}

// Parse an air.struct_type_info node: repeating
// {i32 offset, i32 size, i32 _, str typeName, str memberName} tuples.
void parseStructTypeInfo(const MDNode *node, std::vector<UboMember> &members) {
  if (!node)
    return;
  unsigned n = node->getNumOperands();
  unsigned i = 0;
  while (i + 5 <= n) {
    uint64_t off = 0, sz = 0, extra = 0;
    if (!mdInt(node->getOperand(i), off) ||
        !mdInt(node->getOperand(i + 1), sz) ||
        !mdInt(node->getOperand(i + 2), extra))
      break;
    UboMember m;
    m.offset = static_cast<unsigned>(off);
    m.size = static_cast<unsigned>(sz);
    m.typeName = mdStr(node->getOperand(i + 3)).str();
    m.memberName = mdStr(node->getOperand(i + 4)).str();
    members.push_back(std::move(m));
    i += 5;
  }
}

// Decode one entry node into either an arg or output. The two shapes differ in
// whether the role string or the arg index leads operand 0:
//   input arg:       {i32 argIndex, "air.<role>", ... }          (index leads)
//   render target:   {"air.render_target", i32 idx, i32 _, ...}  (role leads)
//   vertex out/pos:  {"air.position"|"air.vertex_output", ... }  (role leads, no idx)
// So role-leading (rolePos == 0) => output; index-leading => input arg. This is
// also what disambiguates air.position: fragment FragCoord is an index-leading
// input, while vertex Position is a role-leading output.
void decodeEntry(const MDNode *node, Function *entry, InterfaceModel &out) {
  unsigned n = node->getNumOperands();
  if (n == 0)
    return;

  // Find the role string (first recognized air.* role), scanning all operands.
  Role role = Role::Unknown;
  unsigned rolePos = 0;
  bool foundRole = false;
  for (unsigned i = 0; i < n; ++i) {
    if (isMdStr(node->getOperand(i))) {
      Role r = roleFromString(mdStr(node->getOperand(i)));
      if (r != Role::Unknown) {
        role = r;
        rolePos = i;
        foundRole = true;
        break;
      }
    }
  }

  // Role-leading entry => an output (render target / vertex position / varying).
  if (foundRole && rolePos == 0) {
    ReturnField rf;
    rf.role = role;
    // Render targets carry an explicit slot int after the role; vertex outputs
    // don't, so fall back to discovery order (= the return-struct field index).
    bool haveIndex = false;
    for (unsigned i = rolePos + 1; i < n; ++i) {
      uint64_t v = 0;
      if (mdInt(node->getOperand(i), v)) {
        rf.index = static_cast<unsigned>(v);
        haveIndex = true;
        break;
      }
    }
    if (!haveIndex)
      rf.index = static_cast<unsigned>(out.outputs.size());
    for (unsigned i = rolePos + 1; i < n; ++i) {
      StringRef key = mdStr(node->getOperand(i));
      if (key == "air.arg_type_name" && i + 1 < n)
        rf.argTypeName = mdStr(node->getOperand(++i)).str();
      else if (key == "air.arg_name" && i + 1 < n)
        rf.argName = mdStr(node->getOperand(++i)).str();
    }
    out.outputs.push_back(std::move(rf));
    return;
  }

  // Otherwise it is an input argument: operand 0 is the argument index.
  uint64_t leadIndex = 0;
  mdInt(node->getOperand(0), leadIndex);
  ArgInterface a;
  a.argIndex = static_cast<unsigned>(leadIndex);
  a.role = role;
  if (entry && a.argIndex < entry->arg_size())
    a.arg = entry->getArg(a.argIndex);

  for (unsigned i = 1; i < n; ++i) {
    const MDOperand &op = node->getOperand(i);
    if (!isMdStr(op))
      continue;
    StringRef key = mdStr(op);
    if (key.starts_with("user(")) {
      a.userIndex = parseUserIndex(key);
    } else if (key == "air.location_index") {
      uint64_t b = 0, s = 0;
      if (i + 2 < n && mdInt(node->getOperand(i + 1), b) &&
          mdInt(node->getOperand(i + 2), s)) {
        a.binding = static_cast<int>(b);
        a.set = static_cast<int>(s);
        i += 2;
      }
    } else if (key == "air.arg_type_name" && i + 1 < n) {
      a.argTypeName = mdStr(node->getOperand(++i)).str();
    } else if (key == "air.arg_name" && i + 1 < n) {
      a.argName = mdStr(node->getOperand(++i)).str();
    } else if (key == "air.struct_type_info" && i + 1 < n) {
      parseStructTypeInfo(dyn_cast<MDNode>(node->getOperand(++i).get()),
                          a.uboMembers);
    } else if (key == "air.sample") {
      a.isSample = true;
    } else if (key == "air.read") {
      a.isRead = true;
    }
    // air.center / air.perspective / air.no_perspective / air.buffer_size /
    // air.arg_type_size / air.arg_type_align_size: not needed for M2.
  }
  out.args.push_back(std::move(a));
}

} // namespace

bool decodeInterface(Module &M, InterfaceModel &out, Diagnostics &diag) {
  NamedMDNode *nmd = M.getNamedMetadata("air.fragment");
  out.stage = SpirvModule::Fragment;
  if (!nmd) {
    nmd = M.getNamedMetadata("air.vertex");
    out.stage = SpirvModule::Vertex;
  }
  if (!nmd) {
    diag.error("no !air.fragment or !air.vertex metadata (not a shader entry)");
    return false;
  }
  if (nmd->getNumOperands() == 0) {
    diag.error("empty stage metadata");
    return false;
  }

  // One entry function per module in this corpus: take the first.
  const MDNode *top = nmd->getOperand(0);
  if (!top || top->getNumOperands() < 1) {
    diag.error("malformed stage metadata node");
    return false;
  }
  Function *entry = mdconst::dyn_extract_or_null<Function>(top->getOperand(0));
  if (!entry) {
    diag.error("stage metadata does not name an entry function");
    return false;
  }
  out.entry = entry;

  // Remaining operands are list nodes whose children are entry descriptors.
  // Classify each child by its role (no reliance on list position).
  for (unsigned i = 1; i < top->getNumOperands(); ++i) {
    const MDNode *list = dyn_cast_or_null<MDNode>(top->getOperand(i));
    if (!list)
      continue;
    for (const MDOperand &childOp : list->operands()) {
      if (const MDNode *entryNode = dyn_cast_or_null<MDNode>(childOp.get()))
        decodeEntry(entryNode, entry, out);
    }
  }
  return true;
}

} // namespace airlift
