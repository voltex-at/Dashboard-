#pragma once
#include <esp_heap_caps.h>
#include <stddef.h>
#include <stdio.h>
struct HeapSnapshot { size_t internal_free,internal_largest,internal_minimum,psram_free,psram_largest; };
inline HeapSnapshot heap_snapshot(){
  constexpr uint32_t internal=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
  constexpr uint32_t external=MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT;
  return {heap_caps_get_free_size(internal),heap_caps_get_largest_free_block(internal),
    heap_caps_get_minimum_free_size(internal),heap_caps_get_free_size(external),heap_caps_get_largest_free_block(external)};
}
inline void heap_format(char* out,size_t n,const char* stage){
  const auto h=heap_snapshot();
  snprintf(out,n,"HEAP %s internal_free=%lu largest=%lu min=%lu psram_free=%lu psram_largest=%lu",
    stage,(unsigned long)h.internal_free,(unsigned long)h.internal_largest,(unsigned long)h.internal_minimum,
    (unsigned long)h.psram_free,(unsigned long)h.psram_largest);
}
