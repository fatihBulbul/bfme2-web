list(APPEND OPENBFME_SIM_SOURCES
  src/GameLogic/AI/AIRampageStates.cpp
  src/GameLogic/Module/RunOffMapBehavior.cpp
)
openbfme_logic_module(RunOffMapBehavior GameLogic/Module/RunOffMapBehavior.h)
