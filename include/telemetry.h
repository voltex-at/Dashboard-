#pragma once
#include <stdint.h>
#include <cmath>

enum TelemetryBit : uint32_t {
  T_SPEED=1u<<0,T_BATTERY=1u<<1,T_VOLTAGE=1u<<2,T_CURRENT=1u<<3,
  T_POWER=1u<<4,T_RANGE=1u<<5,T_TRIP=1u<<6,T_ODO=1u<<7,
  T_AVG=1u<<8,T_TEMP=1u<<9,T_MODE=1u<<10,T_LEFT=1u<<11,
  T_RIGHT=1u<<12,T_HEADLIGHT=1u<<13,T_CRUISE=1u<<14,T_MOTOR_TEMP=1u<<15,T_UNITS=1u<<16
};
constexpr uint32_t T_ALL=(1u<<17)-1;
// Distance/speed fields retain the device's displayed unit when T_UNITS
// is valid; callers must label them using imperial. No distance calculation
// from provisional speed is performed.
struct Telemetry {
  float speed_kmh=0,battery_pct=0,voltage_v=0,current_a=0,power_w=0,range_km=0;
  float trip_km=0,odo_km=0,avg_kmh=0,temp_c=0,motor_temp_c=0;
  int mode=-1;
  bool connected=false,left=false,right=false,headlight=false,cruise_enabled=false,imperial=false;
  uint32_t valid_mask=0;
  bool speed_provisional=false, motion_detected=false, battery_provisional=false, extended_live=false, voltage_provisional=false;
  bool lamp_pulsing=false;
  bool configuration_valid=false, boot_flag=false, lock_flag=false, ambient_flag=false;
  uint8_t config_limits[4]={};
  uint16_t config_flags=0,live_word=0;
};

// Only a verified protocol decoder may populate production readings.
class TelemetryStore {
  Telemetry state_{};
  uint32_t ticks_[17]{};
public:
  void set_connected(bool connected) {
    if (!connected) state_=Telemetry{};
    state_.connected=connected;
  }
  bool update(TelemetryBit bit,float value,uint32_t now) {
    if (!state_.connected || !std::isfinite(value)) return false;
    switch(bit) {
      case T_SPEED: if(value<0||value>150)return false;state_.speed_kmh=value;break;
      case T_BATTERY: if(value<0||value>100)return false;state_.battery_pct=value;break;
      case T_VOLTAGE: if(value<0||value>100)return false;state_.voltage_v=value;break;
      case T_CURRENT: if(std::fabs(value)>200)return false;state_.current_a=value;break;
      case T_POWER: if(std::fabs(value)>10000)return false;state_.power_w=value;break;
      case T_RANGE: if(value<0||value>500)return false;state_.range_km=value;break;
      case T_TRIP: if(value<0)return false;state_.trip_km=value;break;
      case T_ODO: if(value<0)return false;state_.odo_km=value;break;
      case T_AVG: if(value<0||value>150)return false;state_.avg_kmh=value;break;
      case T_TEMP: if(value< -50||value>180)return false;state_.temp_c=value;break;
      case T_MODE: if(value!=0&&value!=1&&value!=2)return false;state_.mode=int(value);break;
      case T_LEFT: if(value!=0&&value!=1)return false;state_.left=bool(value);break;
      case T_RIGHT: if(value!=0&&value!=1)return false;state_.right=bool(value);break;
      case T_HEADLIGHT: if(value!=0&&value!=1)return false;state_.headlight=bool(value);break;
      case T_CRUISE: if(value!=0&&value!=1)return false;state_.cruise_enabled=bool(value);break;
      case T_MOTOR_TEMP: if(value< -50||value>180)return false;state_.motor_temp_c=value;break;
      case T_UNITS: if(value!=0&&value!=1)return false;state_.imperial=bool(value);break;
      default:return false;
    }
    for(unsigned i=0;i<17;i++)if(uint32_t(bit)==(1u<<i))ticks_[i]=now;
    state_.valid_mask|=bit;return true;
  }
  Telemetry snapshot(uint32_t now) const {
    Telemetry t=state_;
    for(unsigned i=0;i<17;i++){
      const uint32_t timeout=(i==0||i==11||i==12||i==14)?1500:10000;
      if((uint32_t)(now-ticks_[i])>timeout)t.valid_mask&=~(1u<<i);
    }
    return t;
  }
};
