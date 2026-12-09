"use strict";
/// <reference types="emscripten" />
Object.defineProperty(exports, "__esModule", { value: true });
exports.limitConcurrency = exports.memoize = exports.bytesPerDatatypeSample = exports.SoxrQuality = exports.SoxrDatatype = void 0;
var SoxrDatatype;
(function (SoxrDatatype) {
    SoxrDatatype[SoxrDatatype["SOXR_FLOAT32"] = 0] = "SOXR_FLOAT32";
    SoxrDatatype[SoxrDatatype["SOXR_FLOAT64"] = 1] = "SOXR_FLOAT64";
    SoxrDatatype[SoxrDatatype["SOXR_INT32"] = 2] = "SOXR_INT32";
    SoxrDatatype[SoxrDatatype["SOXR_INT16"] = 3] = "SOXR_INT16";
})(SoxrDatatype = exports.SoxrDatatype || (exports.SoxrDatatype = {}));
;
var SoxrQuality;
(function (SoxrQuality) {
    SoxrQuality[SoxrQuality["SOXR_QQ"] = 0] = "SOXR_QQ";
    SoxrQuality[SoxrQuality["SOXR_LQ"] = 1] = "SOXR_LQ";
    SoxrQuality[SoxrQuality["SOXR_MQ"] = 2] = "SOXR_MQ";
    SoxrQuality[SoxrQuality["SOXR_HQ"] = 4] = "SOXR_HQ";
    SoxrQuality[SoxrQuality["SOXR_VHQ"] = 6] = "SOXR_VHQ";
})(SoxrQuality = exports.SoxrQuality || (exports.SoxrQuality = {}));
exports.bytesPerDatatypeSample = {
    [SoxrDatatype.SOXR_FLOAT32]: 4,
    [SoxrDatatype.SOXR_FLOAT64]: 8,
    [SoxrDatatype.SOXR_INT32]: 4,
    [SoxrDatatype.SOXR_INT16]: 2,
};
exports.memoize = (fct) => {
    let res = null;
    const resolver = (...args) => {
        if (res) {
            return res;
        }
        res = fct(...args);
        return res;
    };
    return resolver;
};
exports.limitConcurrency = (fct) => {
    let currentCall = null;
    const resolver = async (...args) => {
        if (currentCall) {
            await currentCall;
        }
        currentCall = fct(...args);
        const res = await currentCall;
        currentCall = null;
        return res;
    };
    return resolver;
};
