/*
 * Copyright(c) 2026 NovaROS
 *
 * This program and the accompanying materials are made available under the
 * terms of the Eclipse Public License v. 2.0 which is available at
 * http://www.eclipse.org/legal/epl-2.0, or the Eclipse Distribution License
 * v. 1.0 which is available at
 * http://www.eclipse.org/org/documents/edl-v10.php.
 *
 * SPDX-License-Identifier: EPL-2.0 OR BSD-3-Clause
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "dds/dds.h"
#include "dds/ddsrt/bswap.h"

#include "test_common.h"

static dds_entity_t dp, tp, rd, wr;

static void publication_guid_init (void)
{
  char topicname[100];
  dp = dds_create_participant (DDS_DOMAIN_DEFAULT, NULL, NULL);
  CU_ASSERT_FATAL (dp > 0);

  create_unique_topic_name ("publication_guid", topicname, sizeof (topicname));
  tp = dds_create_topic (dp, &Space_Type1_desc, topicname, NULL, NULL);
  CU_ASSERT_FATAL (tp > 0);

  rd = dds_create_reader (dp, tp, NULL, NULL);
  CU_ASSERT_FATAL (rd > 0);

  wr = dds_create_writer (dp, tp, NULL, NULL);
  CU_ASSERT_FATAL (wr > 0);
}

static void publication_guid_fini (void)
{
  dds_return_t rc;
  rc = dds_delete (dp);
  CU_ASSERT_FATAL (rc == 0);
}

/* Test that dds_sample_info_t has publication_guid field with correct size */
CU_Test(ddsc_publication_guid, sample_info_field)
{
  dds_sample_info_t info;
  memset (&info, 0, sizeof (info));

  /* publication_guid should be a dds_guid_t with 16 bytes */
  CU_ASSERT (sizeof (info.publication_guid.v) == 16);

  /* Set a test pattern and verify */
  for (size_t i = 0; i < 16; i++) {
    info.publication_guid.v[i] = (uint8_t) i;
  }

  for (size_t i = 0; i < 16; i++) {
    CU_ASSERT (info.publication_guid.v[i] == (uint8_t) i);
  }
}

/* Test that publication_guid is populated when reading samples */
CU_Test(ddsc_publication_guid, read_populates_guid, .init = publication_guid_init, .fini = publication_guid_fini)
{
  dds_return_t rc;
  Space_Type1 sample = { 1, 2, 3 };
  void *samples[1] = { NULL };
  dds_sample_info_t infos[1];

  /* Write a sample */
  rc = dds_write (wr, &sample);
  CU_ASSERT_FATAL (rc == 0);

  /* Wait for sample to be available */
  dds_sleepfor (DDS_MSECS (100));

  /* Read the sample */
  samples[0] = &sample;
  rc = dds_read (rd, samples, infos, 1, 1);
  CU_ASSERT_FATAL (rc == 1);

  /* publication_guid should be set (not all zeros) */
  bool has_nonzero = false;
  for (size_t i = 0; i < 16; i++) {
    if (infos[0].publication_guid.v[i] != 0) {
      has_nonzero = true;
      break;
    }
  }
  CU_ASSERT (has_nonzero);

  /* publication_handle and publication_guid should both be set */
  CU_ASSERT (infos[0].publication_handle != 0);
}

/* Test that publication_guid matches the publisher's GUID */
CU_Test(ddsc_publication_guid, guid_matches_publisher, .init = publication_guid_init, .fini = publication_guid_fini)
{
  dds_return_t rc;
  Space_Type1 sample = { 10, 20, 30 };
  void *samples[1] = { NULL };
  dds_sample_info_t infos[1];
  dds_guid_t writer_guid;

  /* Get the writer's GUID */
  rc = dds_get_guid (wr, &writer_guid);
  CU_ASSERT_FATAL (rc == DDS_RETCODE_OK);

  /* Write a sample */
  rc = dds_write (wr, &sample);
  CU_ASSERT_FATAL (rc == 0);

  /* Wait for sample to be available */
  dds_sleepfor (DDS_MSECS (100));

  /* Read the sample */
  samples[0] = &sample;
  rc = dds_read (rd, samples, infos, 1, 1);
  CU_ASSERT_FATAL (rc == 1);

  /* The publication_guid should match the writer's GUID */
  CU_ASSERT (memcmp (infos[0].publication_guid.v, writer_guid.v, sizeof (dds_guid_t)) == 0);
}

/* Test that publication_guid is different for different writers */
CU_Test(ddsc_publication_guid, different_writers, .init = publication_guid_init, .fini = publication_guid_fini)
{
  dds_return_t rc;
  dds_entity_t wr2;
  Space_Type1 sample = { 100, 200, 300 };
  void *samples[1] = { NULL };
  dds_sample_info_t infos[1];
  dds_guid_t guid1, guid2;

  /* Create a second writer */
  wr2 = dds_create_writer (dp, tp, NULL, NULL);
  CU_ASSERT_FATAL (wr2 > 0);

  /* Write from first writer */
  rc = dds_write (wr, &sample);
  CU_ASSERT_FATAL (rc == 0);

  dds_sleepfor (DDS_MSECS (100));

  samples[0] = &sample;
  rc = dds_read (rd, samples, infos, 1, 1);
  CU_ASSERT_FATAL (rc == 1);
  memcpy (guid1.v, infos[0].publication_guid.v, sizeof (dds_guid_t));

  /* Write from second writer */
  sample.long_1 = 200;
  rc = dds_write (wr2, &sample);
  CU_ASSERT_FATAL (rc == 0);

  dds_sleepfor (DDS_MSECS (100));

  samples[0] = &sample;
  rc = dds_take (rd, samples, infos, 1, 1);
  CU_ASSERT_FATAL (rc >= 1);

  /* Find the sample from the second writer */
  while (rc > 0) {
    bool found = false;
    for (int i = 0; i < rc; i++) {
      if (((Space_Type1 *) samples[i])->long_1 == 200) {
        memcpy (guid2.v, infos[i].publication_guid.v, sizeof (dds_guid_t));
        found = true;
        break;
      }
    }
    if (found) break;
    rc = dds_take (rd, samples, infos, 1, 1);
  }

  /* The GUIDs should be different */
  CU_ASSERT (memcmp (guid1.v, guid2.v, sizeof (dds_guid_t)) != 0);
}
