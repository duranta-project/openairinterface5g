/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <gtest/gtest.h>
#include <atomic>
#include <thread>
#include <vector>
extern "C" {
#include "openair2/LAYER2/nr_pdcp/nr_pdcp_ue_manager.h"
#include "common/utils/LOG/log.h"
}

/* a stand-in entity: counts its deletions */
struct test_entity {
  nr_pdcp_entity_t e;
  std::atomic<int> *deleted;
  int64_t uses; /* changed only with the UE lock held */
};

static void delete_test_entity(nr_pdcp_entity_t *e)
{
  test_entity *t = (test_entity *)e;
  (*t->deleted)++;
  delete t;
}

/* one manager for the process, as in OAI: it has no destructor; each test
 * removes the UEs it made */
static nr_pdcp_ue_manager_t *manager()
{
  static nr_pdcp_ue_manager_t *m = new_nr_pdcp_ue_manager(1);
  return m;
}

static test_entity *add_entity(nr_pdcp_ue_t *ue, std::atomic<int> *deleted)
{
  test_entity *t = new test_entity{};
  t->e.delete_entity = delete_test_entity;
  t->deleted = deleted;
  ue->srb[0] = &t->e;
  return t;
}

TEST(nr_pdcp_ue_manager, removed_ue_lives_until_put)
{
  nr_pdcp_ue_manager_t *m = manager();
  std::atomic<int> deleted{0};
  nr_pdcp_ue_t *ue = nr_pdcp_manager_get_ue_locked(m, 7);
  add_entity(ue, &deleted);

  nr_pdcp_manager_lock(m);
  nr_pdcp_manager_remove_ue(m, 7);
  nr_pdcp_manager_unlock(m);
  EXPECT_EQ(deleted, 0) << "still held";
  EXPECT_EQ(nr_pdcp_manager_get_ue_count(m), 0);

  nr_pdcp_manager_put_ue(m, ue);
  EXPECT_EQ(deleted, 1);
}

TEST(nr_pdcp_ue_manager, unheld_ue_freed_on_remove)
{
  nr_pdcp_ue_manager_t *m = manager();
  std::atomic<int> deleted{0};
  nr_pdcp_ue_t *ue = nr_pdcp_manager_get_ue_locked(m, 3);
  add_entity(ue, &deleted);
  nr_pdcp_manager_put_ue(m, ue);

  nr_pdcp_manager_lock(m);
  nr_pdcp_manager_remove_ue(m, 3);
  nr_pdcp_manager_unlock(m);
  EXPECT_EQ(deleted, 1);
}

/* threads use UEs while another removes and re-creates them: the UE lock
 * serializes the users of a UE, and no UE is freed while in use */
TEST(nr_pdcp_ue_manager, parallel_use_and_remove)
{
  nr_pdcp_ue_manager_t *m = manager();
  std::atomic<int> deleted{0};
  std::atomic<int> created{0};
  std::atomic<bool> stop{false};
  std::atomic<int64_t> uses{0};
  const int n_ues = 4;

  auto user = [&](int seed) {
    unsigned r = seed;
    for (int i = 0; i < 20000; i++) {
      r = r * 1103515245 + 12345;
      nr_pdcp_ue_t *ue = nr_pdcp_manager_get_ue_locked(m, 1 + (r >> 16) % n_ues);
      if (ue->srb[0] == NULL) {
        add_entity(ue, &deleted);
        created++;
      }
      test_entity *t = (test_entity *)ue->srb[0];
      int64_t before = t->uses;
      std::this_thread::yield();
      t->uses = before + 1;
      uses++;
      nr_pdcp_manager_put_ue(m, ue);
    }
  };
  std::thread remover([&] {
    unsigned r = 99;
    while (!stop) {
      r = r * 1103515245 + 12345;
      nr_pdcp_manager_lock(m);
      nr_pdcp_manager_remove_ue(m, 1 + (r >> 16) % n_ues);
      nr_pdcp_manager_unlock(m);
      std::this_thread::yield();
    }
  });
  std::vector<std::thread> users;
  for (int t = 0; t < 4; t++)
    users.emplace_back(user, t + 1);
  for (auto &t : users)
    t.join();
  stop = true;
  remover.join();

  /* remaining UEs: their counters plus the removed ones cannot be checked
   * against uses, but nothing was freed while held (ASan/TSan) and every
   * entity created is deleted once removed */
  for (int id = 1; id <= n_ues; id++) {
    nr_pdcp_manager_lock(m);
    nr_pdcp_manager_remove_ue(m, id);
    nr_pdcp_manager_unlock(m);
  }
  EXPECT_EQ(deleted, created);
  EXPECT_EQ(uses, 4 * 20000);
}

int main(int argc, char **argv)
{
  logInit();
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
