class ReproducibilityTest;
  rand int x;
  rand int y;
  rand int z;

  constraint c_basic {
    x > 10;
    x < 100;
    y >= x;
    y <= 50;
    (x + y) == z;
  }
endclass : ReproducibilityTest

module test_reproducibility;

    import "DPI-C" function int getRandom(
        string signal_path,
        int unsigned seed
    );

    import "DPI-C" function void randomizerCleanup();

    static longint unsigned seed = $get_initial_random_seed();

    ReproducibilityTest t = new();

    // Test parameters
    int unsigned N_SAMPLES = 100;
    
    // Arrays to store first run values
    int first_run_x[100];
    int first_run_y[100];
    int first_run_z[100];
    
    // Counters
    int mismatches = 0;
    int i;

    initial begin
        $display("========================================================");
        $display("   REPRODUCIBILITY TEST");
        $display("========================================================");
        $display("Testing that randomizer produces identical sequences");
        $display("when reinitialized with the same seed");
        $display("Seed: %0d", seed);
        $display("Number of samples: %0d", N_SAMPLES);
        
        // ===== FIRST RUN =====
        $display("\n=== FIRST RUN: Generating and saving values ===");
        for (i = 0; i < N_SAMPLES; i++) begin
            assert(getRandom("test_reproducibility.t", seed));
            
            first_run_x[i] = t.x;
            first_run_y[i] = t.y;
            first_run_z[i] = t.z;
            
            if (i < 5) begin
                $display("Sample %0d: x=%0d, y=%0d, z=%0d", i, t.x, t.y, t.z);
            end
        end
        $display("... (%0d more samples)", N_SAMPLES - 5);
        
        // ===== CLEANUP =====
        $display("\n=== CLEANUP: Resetting randomizer ===");
        randomizerCleanup();
        $display("Randomizer cleaned up");
        
        // ===== SECOND RUN =====
        $display("\n=== SECOND RUN: Regenerating and comparing values ===");
        for (i = 0; i < N_SAMPLES; i++) begin
            assert(getRandom("test_reproducibility.t", seed));
            
            // Compare with saved values
            if (t.x != first_run_x[i] || 
                t.y != first_run_y[i] || 
                t.z != first_run_z[i]) begin
                
                $display("MISMATCH at sample %0d:", i);
                $display("  First run:  x=%0d, y=%0d, z=%0d", 
                         first_run_x[i], first_run_y[i], first_run_z[i]);
                $display("  Second run: x=%0d, y=%0d, z=%0d", 
                         t.x, t.y, t.z);
                mismatches++;
            end else begin
                if (i < 5) begin
                    $display("Sample %0d: MATCH - x=%0d, y=%0d, z=%0d", i, t.x, t.y, t.z);
                end
            end
        end
        
        if (mismatches == 0) begin
            $display("... (%0d more samples)", N_SAMPLES - 5);
        end
        
        // ===== RESULTS =====
        $display("\n========================================================");
        $display("   RESULTS");
        $display("========================================================");
        $display("Total samples tested: %0d", N_SAMPLES);
        $display("Matches: %0d", N_SAMPLES - mismatches);
        $display("Mismatches: %0d", mismatches);
        
        if (mismatches == 0) begin
            $display("\nTEST PASSED: Perfect reproducibility");
            $display("  All %0d samples matched between runs", N_SAMPLES);
        end else begin
            $display("\nTEST FAILED: Reproducibility not guaranteed");
            $display("  %0d/%0d samples did not match", mismatches, N_SAMPLES);
        end
        $display("========================================================");
        
        randomizerCleanup();
        $finish;
    end

endmodule