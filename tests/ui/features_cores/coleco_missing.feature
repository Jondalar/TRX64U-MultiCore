# core: coleco
Feature: The missing-BIOS page of the ColecoVision core (T281 ux-review; run with UI_COLECO_NOROM=1, which leaves coleco.rom off the stick; pictures only)

  Scenario: No BIOS on the stick
    When I wait 16000 ms
    Then I save the picture "coleco-missing-bios"
