/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/**
 * @file test_spectrum_validity.c
 * @brief validityPeriod of the Spectrum SM PRB block (control 1) and sensing
 * policy (control 2): milliseconds, 1..3600000 (libe3 E3SM-SPEC).
 *
 *
 * - The decoders take 1..3600000 and refuse anything else, in APER, JSON and
 *   (when built with it) Protobuf. A control without the field decodes as 0.
 * - A sensing policy with a validityPeriod has the APER octets of E3SM-SPEC.
 * - The validity thread ends a control when its deadline runs out, once; a
 *   newer control or a clear replaces the deadline; stop drops every deadline.
 */

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "common/utils/LOG/log.h"
#include "openair2/E3AP/config/e3_config.h" /* E3_ENCODING_* */
#include "openair2/E3AP/service_models/spectrum_sm/spectrum_dec.h"
#include "openair2/E3AP/service_models/spectrum_sm/spectrum_validity.h"

#include "E3SM_Spectrum-DAppControlData.h"
#include "E3SM_Spectrum-DAppControlPayload.h"
#include "E3SM_Spectrum-PRBBlacklistControl.h"
#include "E3SM_Spectrum-SensingPolicyControl.h"
#include "aper_encoder.h"
#ifdef E3_SM_HAVE_PROTOBUF
#include "e3sm_spectrum.pb-c.h"
#endif

/* The decoders read the active format from the agent; drive it from the test. */
static int g_encoding = E3_ENCODING_ASN1;
int e3_get_encoding(void)
{
  return g_encoding;
}

static int checks, failures;
#define CHECK(cond, ...)                                    \
  do {                                                      \
    checks++;                                               \
    if (!(cond)) {                                          \
      failures++;                                           \
      fprintf(stderr, "FAIL line %d: ", __LINE__);          \
      fprintf(stderr, __VA_ARGS__);                         \
      fprintf(stderr, "\n");                                \
    }                                                       \
  } while (0)

#define REFUSED (-2L)
#define ABSENT (-1L)

/* ---------------------------------------------------------------- decoders */

static size_t aper_control(bool policy, long validity, const long *mask, uint8_t *buf, size_t cap)
{
  E3SM_Spectrum_DAppControlData_t *d = calloc(1, sizeof(*d));
  long **field;
  if (policy) {
    E3SM_Spectrum_SensingPolicyControl_t *c = calloc(1, sizeof(*c));
    d->controlPayload.present = E3SM_Spectrum_DAppControlPayload_PR_sensingPolicyControl;
    d->controlPayload.choice.sensingPolicyControl = c;
    for (int i = 0; i < 20; i++) {
      long *v = calloc(1, sizeof(*v));
      *v = mask ? mask[i] : 3;
      ASN_SEQUENCE_ADD(&c->maskPerSlot.list, v);
    }
    field = &c->validityPeriod;
  } else {
    E3SM_Spectrum_PRBBlacklistControl_t *c = calloc(1, sizeof(*c));
    d->controlPayload.present = E3SM_Spectrum_DAppControlPayload_PR_prbBlacklistControl;
    d->controlPayload.choice.prbBlacklistControl = c;
    long *v = calloc(1, sizeof(*v));
    *v = 5;
    ASN_SEQUENCE_ADD(&c->blacklistedPRBs.list, v);
    field = &c->validityPeriod;
  }
  if (validity != ABSENT) {
    *field = calloc(1, sizeof(long));
    **field = validity;
  }
  asn_enc_rval_t r = aper_encode_to_buffer(&asn_DEF_E3SM_Spectrum_DAppControlData, NULL, d, buf, cap);
  ASN_STRUCT_FREE(asn_DEF_E3SM_Spectrum_DAppControlData, d);
  return r.encoded < 0 ? 0 : (size_t)(r.encoded + 7) / 8;
}

/* REFUSED, or the decoded validity_period (0 when absent). */
static long decode(bool policy, const uint8_t *buf, size_t len)
{
  long v;
  if (policy) {
    spectrum_sensing_policy_t *p = spectrum_decode_sensing_policy((uint8_t *)buf, len);
    if (!p)
      return REFUSED;
    v = p->validity_period;
    spectrum_free_sensing_policy(p);
  } else {
    spectrum_prb_control_t *c = spectrum_decode_prb_control((uint8_t *)buf, len);
    if (!c)
      return REFUSED;
    v = c->validity_period;
    spectrum_free_decoded_control(c);
  }
  return v;
}

static long decode_aper(bool policy, long validity)
{
  uint8_t buf[512];
  size_t n = aper_control(policy, validity, NULL, buf, sizeof(buf));
  return n == 0 ? REFUSED : decode(policy, buf, n);
}

/* `value` is the JSON text of validityPeriod, NULL to leave it out. */
static long decode_json(bool policy, const char *value)
{
  char s[512];
  const char *inner = policy ? "\"sensingPolicyControl\":{\"maskPerSlot\":[3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3]"
                             : "\"prbBlacklistControl\":{\"blacklistedPRBs\":[5]";
  snprintf(s, sizeof(s), "{\"controlPayload\":{%s%s%s}}}", inner, value ? ",\"validityPeriod\":" : "", value ? value : "");
  return decode(policy, (const uint8_t *)s, strlen(s));
}

#ifdef E3_SM_HAVE_PROTOBUF
static long decode_protobuf(bool policy, long validity)
{
  uint8_t buf[512];
  E3sm__Spectrum__V1__SpectrumDAppControlData d = E3SM__SPECTRUM__V1__SPECTRUM_DAPP_CONTROL_DATA__INIT;
  E3sm__Spectrum__V1__SpectrumPRBBlacklistControl prb = E3SM__SPECTRUM__V1__SPECTRUM_PRBBLACKLIST_CONTROL__INIT;
  E3sm__Spectrum__V1__SpectrumSensingPolicyControl pol = E3SM__SPECTRUM__V1__SPECTRUM_SENSING_POLICY_CONTROL__INIT;
  uint32_t prbs[1] = {5};
  uint32_t mask[20];
  for (int i = 0; i < 20; i++)
    mask[i] = 3;
  if (policy) {
    pol.n_mask_per_slot = 20;
    pol.mask_per_slot = mask;
    pol.has_validity_period = validity != ABSENT;
    pol.validity_period = validity == ABSENT ? 0 : (uint32_t)validity;
    d.control_payload_case = E3SM__SPECTRUM__V1__SPECTRUM_DAPP_CONTROL_DATA__CONTROL_PAYLOAD_SENSING_POLICY_CONTROL;
    d.sensing_policy_control = &pol;
  } else {
    prb.n_blacklisted_prbs = 1;
    prb.blacklisted_prbs = prbs;
    prb.has_validity_period = validity != ABSENT;
    prb.validity_period = validity == ABSENT ? 0 : (uint32_t)validity;
    d.control_payload_case = E3SM__SPECTRUM__V1__SPECTRUM_DAPP_CONTROL_DATA__CONTROL_PAYLOAD_PRB_BLACKLIST_CONTROL;
    d.prb_blacklist_control = &prb;
  }
  size_t n = e3sm__spectrum__v1__spectrum_dapp_control_data__pack(&d, buf);
  return decode(policy, buf, n);
}
#endif

static void test_decoders(void)
{
  for (int p = 0; p <= 1; p++) {
    const bool policy = p == 1;
    const char *what = policy ? "policy" : "block";

    g_encoding = E3_ENCODING_ASN1;
    CHECK(decode_aper(policy, 1) == 1, "APER %s 1", what);
    CHECK(decode_aper(policy, 60000) == 60000, "APER %s 60000", what);
    CHECK(decode_aper(policy, 3600000) == 3600000, "APER %s 3600000", what);
    CHECK(decode_aper(policy, ABSENT) == 0, "APER %s absent", what);
    CHECK(decode_aper(policy, 3600001) == REFUSED, "APER %s 3600001 is not encoded", what);

    g_encoding = E3_ENCODING_JSON;
    CHECK(decode_json(policy, "60000") == 60000, "JSON %s 60000", what);
    CHECK(decode_json(policy, "3600000") == 3600000, "JSON %s 3600000", what);
    CHECK(decode_json(policy, NULL) == 0, "JSON %s absent", what);
    const char *bad[] = {"0", "-5", "3600001", "5000000000", "\"60000\"", "60.5", "true"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
      CHECK(decode_json(policy, bad[i]) == REFUSED, "JSON %s %s refused", what, bad[i]);

#ifdef E3_SM_HAVE_PROTOBUF
    g_encoding = E3_ENCODING_PROTOBUF;
    CHECK(decode_protobuf(policy, 60000) == 60000, "Protobuf %s 60000", what);
    CHECK(decode_protobuf(policy, ABSENT) == 0, "Protobuf %s absent", what);
    CHECK(decode_protobuf(policy, 0) == REFUSED, "Protobuf %s 0 refused", what);
    CHECK(decode_protobuf(policy, 3600001) == REFUSED, "Protobuf %s 3600001 refused", what);
#endif
  }

  /* The APER encoder will not write 3600001, so write it by hand: the octets
   * of 3600000 (offset 3599999 = 0x36ee7f) with the last octet raised. The
   * generated decoder takes it; spectrum_dec.c must refuse it. */
  g_encoding = E3_ENCODING_ASN1;
  uint8_t buf[512];
  size_t n = aper_control(false, 3600000, NULL, buf, sizeof(buf));
  int at = -1;
  for (size_t i = 0; i + 2 < n; i++)
    if (buf[i] == 0x36 && buf[i + 1] == 0xee && buf[i + 2] == 0x7f)
      at = (int)i;
  CHECK(at >= 0, "3600000 found in the APER octets");
  if (at >= 0) {
    buf[at + 2] = 0x80;
    CHECK(decode(false, buf, n) == REFUSED, "APER block 3600001, written by hand, refused");
  }

  /* E3SM-SPEC's octets for this policy, from its grammar (libe3
   * docs/e3sm/spectrum/04-encoding.md): masks 0,3,0,3,..., 1500 ms. */
  const long mask[20] = {0, 3, 0, 3, 0, 3, 0, 3, 0, 3, 0, 3, 0, 3, 0, 3, 0, 3, 0, 3};
  static const char spec_hex[] =
      "802d44c0000000030000000300000003000000030000000300000003000000030000000300000003000000034005db";
  n = aper_control(true, 1500, mask, buf, sizeof(buf));
  char hex[2 * sizeof(buf) + 1] = {0};
  for (size_t i = 0; i < n; i++)
    snprintf(hex + 2 * i, 3, "%02x", buf[i]);
  CHECK(strcmp(hex, spec_hex) == 0, "sensing policy with 1500 ms: %s, E3SM-SPEC has %s", hex, spec_hex);
}

/* ---------------------------------------------------------- validity thread */

static atomic_int fired[SPECTRUM_VALIDITY_COUNT];
static atomic_llong fired_at_ms[SPECTRUM_VALIDITY_COUNT];
static atomic_llong t0_ms;

static long long now_ms(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void on_expired(spectrum_validity_kind_t kind)
{
  atomic_fetch_add(&fired[kind], 1);
  atomic_store(&fired_at_ms[kind], now_ms() - atomic_load(&t0_ms));
}

static void reset(void)
{
  for (int k = 0; k < SPECTRUM_VALIDITY_COUNT; k++) {
    atomic_store(&fired[k], 0);
    atomic_store(&fired_at_ms[k], -1);
  }
  atomic_store(&t0_ms, now_ms());
}

static void set(spectrum_validity_kind_t kind, uint32_t ms)
{
  spectrum_validity_lock();
  spectrum_validity_set_locked(kind, ms);
  spectrum_validity_unlock();
}

static void sleep_ms(unsigned ms)
{
  usleep(ms * 1000u);
}

static void test_validity_thread(void)
{
  const spectrum_validity_kind_t block = SPECTRUM_VALIDITY_PRB_BLOCK;
  const spectrum_validity_kind_t policy = SPECTRUM_VALIDITY_SENSING_POLICY;

  CHECK(spectrum_validity_start(on_expired), "start");
  CHECK(spectrum_validity_start(on_expired), "a second start does nothing and returns true");

  reset();
  set(block, 50);
  sleep_ms(200);
  CHECK(fired[block] == 1, "50 ms: fired %d times", fired[block]);
  CHECK(fired_at_ms[block] >= 50 && fired_at_ms[block] < 150, "50 ms: fired at %lld ms", (long long)fired_at_ms[block]);

  reset();
  set(block, 0);
  sleep_ms(100);
  CHECK(fired[block] == 0, "no validity: fired %d times", fired[block]);

  reset();
  set(block, 300);
  sleep_ms(20);
  set(block, 50);
  sleep_ms(400);
  CHECK(fired[block] == 1, "300 then 50: fired %d times", fired[block]);
  CHECK(fired_at_ms[block] >= 70 && fired_at_ms[block] < 170, "300 then 50: fired at %lld ms", (long long)fired_at_ms[block]);

  reset();
  set(block, 50);
  sleep_ms(20);
  set(block, 300);
  sleep_ms(150);
  CHECK(fired[block] == 0, "50 then 300: fired early");
  sleep_ms(250);
  CHECK(fired[block] == 1, "50 then 300: fired %d times", fired[block]);

  reset();
  set(block, 100);
  sleep_ms(20);
  set(block, 0);
  sleep_ms(200);
  CHECK(fired[block] == 0, "cleared: fired %d times", fired[block]);

  reset();
  set(policy, 120);
  set(block, 40);
  sleep_ms(250);
  CHECK(fired[block] == 1 && fired[policy] == 1, "both kinds: block %d, policy %d", fired[block], fired[policy]);
  CHECK(fired_at_ms[block] < fired_at_ms[policy], "both kinds: block at %lld, policy at %lld ms",
        (long long)fired_at_ms[block], (long long)fired_at_ms[policy]);

  /* An install that holds the lock past the old deadline sets a new one; the
   * old deadline must not end the new control. */
  reset();
  set(block, 30);
  spectrum_validity_lock();
  sleep_ms(80);
  spectrum_validity_set_locked(block, 200);
  spectrum_validity_unlock();
  sleep_ms(60);
  CHECK(fired[block] == 0, "install under the lock: the old deadline fired");
  sleep_ms(250);
  CHECK(fired[block] == 1, "install under the lock: fired %d times", fired[block]);

  reset();
  set(block, 50);
  spectrum_validity_stop();
  sleep_ms(150);
  CHECK(fired[block] == 0, "stop drops the deadlines: fired %d times", fired[block]);
  spectrum_validity_stop(); /* a second stop does nothing */

  set(block, 30); /* while stopped */
  reset();
  CHECK(spectrum_validity_start(on_expired), "restart");
  sleep_ms(80);
  CHECK(fired[block] == 0, "start drops a deadline set while stopped");
  set(block, 40);
  sleep_ms(150);
  CHECK(fired[block] == 1, "after a restart: fired %d times", fired[block]);
  spectrum_validity_stop();
}

int main(void)
{
  /* The decoders log on their failure paths; LOG_E dereferences state that
   * only logInit() sets up. */
  logInit();

  test_decoders();
  test_validity_thread();
  printf("%s: %d checks, %d failures\n", failures ? "FAILED" : "PASSED", checks, failures);
  return failures != 0;
}
