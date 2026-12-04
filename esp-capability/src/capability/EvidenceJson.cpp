#include "Evidence.h"

#include "Identity.h"

#include <stdio.h>
#include <string.h>

namespace cap {
namespace {

void copyText(char* dst, unsigned cap, const char* src) {
    if (cap == 0) {
        return;
    }
    if (src == 0) {
        dst[0] = 0;
        return;
    }
    unsigned i = 0;
    for (; src[i] != 0 && i + 1 < cap; ++i) {
        dst[i] = src[i];
    }
    dst[i] = 0;
}

class Buf {
public:
    Buf(char* out, unsigned cap) : out_(out), cap_(cap), n_(0), bad_(false) {
        if (out_ != 0 && cap_ > 0) {
            out_[0] = 0;
        } else {
            bad_ = true;
        }
    }

    bool ok() const { return !bad_; }
    unsigned length() const { return n_; }

    void raw(const char* text) {
        if (bad_ || text == 0) {
            return;
        }
        for (unsigned i = 0; text[i] != 0; ++i) {
            push(text[i]);
        }
    }

    void ch(char c) { push(c); }

    void jsonString(const char* text) {
        ch('"');
        if (text != 0) {
            for (unsigned i = 0; text[i] != 0; ++i) {
                const unsigned char c = static_cast<unsigned char>(text[i]);
                if (c == '"' || c == '\\') {
                    push('\\');
                    push(static_cast<char>(c));
                } else if (c < 0x20) {
                    char esc[8];
                    snprintf(esc, sizeof(esc), "\\u%04x", c);
                    raw(esc);
                } else {
                    push(static_cast<char>(c));
                }
            }
        }
        ch('"');
    }

    void key(const char* name) {
        jsonString(name);
        ch(':');
    }

private:
    void push(char c) {
        if (bad_) {
            return;
        }
        if (n_ + 1 >= cap_) {
            bad_ = true;
            if (cap_ > 0) {
                out_[0] = 0;
            }
            return;
        }
        out_[n_++] = c;
        out_[n_] = 0;
    }

    char* out_;
    unsigned cap_;
    unsigned n_;
    bool bad_;
};

}  // namespace

void fillEvidence(Evidence& ev, const char* testId, const char* capability, Result result,
                  const char* classification, const char* confidence, const char* reason,
                  const char* auditRefs, const char* note) {
    copyText(ev.schema, sizeof(ev.schema), "esp-capability.evidence.v2");
    copyText(ev.test_id, sizeof(ev.test_id), testId);
    copyText(ev.capability, sizeof(ev.capability), capability);
    copyText(ev.result, sizeof(ev.result), resultName(result));
    copyText(ev.classification, sizeof(ev.classification), classification);
    copyText(ev.confidence, sizeof(ev.confidence), confidence);
    copyText(ev.reason, sizeof(ev.reason), reason);
    copyText(ev.audit_refs, sizeof(ev.audit_refs), auditRefs);
    copyText(ev.note, sizeof(ev.note), note);
}

unsigned writeEvidenceJson(const Evidence& ev, const Identity& id, char* out, unsigned cap) {
    Buf b(out, cap);
    b.ch('{');
    b.key("schema");
    b.jsonString(ev.schema);
    b.raw(",\"test\":");
    b.jsonString(ev.test_id);
    b.raw(",\"test_id\":");
    b.jsonString(ev.test_id);
    b.raw(",\"capability\":");
    b.jsonString(ev.capability);
    b.raw(",\"timestamp_ms\":");
    char num[16];
    snprintf(num, sizeof(num), "%u", static_cast<unsigned>(id.uptime_ms));
    b.raw(num);
    b.raw(",\"device_mac\":");
    b.jsonString(id.mac);
    b.raw(",\"device\":{");
    b.key("chip");
    b.jsonString(id.chip);
    b.raw(",\"mac\":");
    b.jsonString(id.mac);
    b.raw(",\"package\":");
    b.jsonString(id.package_name);
    b.raw(",\"module\":");
    b.jsonString(id.module_name);
    b.raw(",\"cores\":");
    snprintf(num, sizeof(num), "%u", static_cast<unsigned>(id.cores));
    b.raw(num);
    b.raw(",\"chip_revision_raw\":");
    snprintf(num, sizeof(num), "%u", static_cast<unsigned>(id.chip_revision_raw));
    b.raw(num);
    b.raw(",\"reset_reason\":");
    b.jsonString(id.reset_reason);
    b.ch('}');
    b.raw(",\"original_firmware\":null");
    b.raw(",\"capability_firmware\":{");
    b.key("project");
    b.jsonString(id.project_version);
    b.raw(",\"git\":");
    b.jsonString(id.git);
    b.raw(",\"build_utc\":");
    b.jsonString(id.build_utc);
    b.raw(",\"hub_base\":");
    b.jsonString(id.hub_base);
    b.raw(",\"idf\":");
    b.jsonString(id.idf_version);
    b.ch('}');
    b.raw(",\"configuration\":{}");
    b.raw(",\"measurement\":");
    if (ev.measurement_json[0] == '{') {
        b.raw(ev.measurement_json);
    } else {
        b.raw("{}");
    }
    b.raw(",\"result\":");
    b.jsonString(ev.result);
    b.raw(",\"classification\":");
    b.jsonString(ev.classification);
    b.raw(",\"confidence\":");
    b.jsonString(ev.confidence);
    b.raw(",\"reason\":");
    b.jsonString(ev.reason);
    b.raw(",\"audit_refs\":[");
    if (ev.audit_refs[0] != 0) {
        b.jsonString(ev.audit_refs);
    }
    b.raw("],\"note\":");
    b.jsonString(ev.note);
    b.ch('}');
    if (!b.ok()) {
        return 0;
    }
    return b.length();
}

}  // namespace cap
