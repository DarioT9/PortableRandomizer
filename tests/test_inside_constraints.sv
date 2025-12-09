class InsideTest;
  rand int value1;
  rand int value2;
  rand int value3;
  rand int array1[5];

  constraint c_inside {
    // Simple value list
    value1 inside {10, 20, 30, 40};
    
    // Range and values
    value2 inside {[0:10], 50, 100, [200:210]};
    
    // Negated inside
    !(value3 inside {[5:15]});
    value3 inside {[0:50]};
    
    // Array elements with inside
    foreach(array1[i]) {
      array1[i] inside {[1:10]};
    }
  }
endclass : InsideTest

module test_inside_constraints;

    import "DPI-C" function int getRandom(
        string signal_path,
        int unsigned seed
    );

    import "DPI-C" function void randomizerCleanup();

    static longint unsigned seed = $get_initial_random_seed();

    InsideTest t = new();
    int unsigned N_SAMPLES = 10000;

    // Statistics tracking
    int value1_counts[int];
    int value2_ranges[4]; // [0:10], 50, 100, [200:210]
    
    initial begin
        $display("========================================================");
        $display("   INSIDE CONSTRAINTS TEST");
        $display("========================================================");

        // Test custom randomizer
        run_test(1'b0);
        
        // Test native randomize
        run_test(1'b1);
        
        randomizerCleanup();
        $finish;
    end

    task run_test(bit use_builtin);
        static int pass_count = 0;
        int violations;
        
        if (use_builtin)
            $display("\n=== TESTING randomize() ===");
        else
            $display("\n=== TESTING getRandom() ===");
        
        // Reset counters
        value1_counts.delete();
        value2_ranges = '{default: 0};
        
        repeat (N_SAMPLES) begin
            if (use_builtin) begin
                assert(t.randomize());
            end else begin
                assert(getRandom("test_inside_constraints.t", seed));
            end
            
            violations = 0;
            
            // Verify value1 inside {10, 20, 30, 40}
            if (!(t.value1 inside {10, 20, 30, 40})) begin
                $display("ERROR: value1 not in {10,20,30,40} (value1=%0d)", t.value1);
                violations++;
            end else begin
                if (value1_counts.exists(t.value1))
                    value1_counts[t.value1]++;
                else
                    value1_counts[t.value1] = 1;
            end
            
            // Verify value2 inside {[0:10], 50, 100, [200:210]}
            if (!(t.value2 inside {[0:10], 50, 100, [200:210]})) begin
                $display("ERROR: value2 not in allowed set (value2=%0d)", t.value2);
                violations++;
            end else begin
                if (t.value2 inside {[0:10]}) value2_ranges[0]++;
                else if (t.value2 == 50) value2_ranges[1]++;
                else if (t.value2 == 100) value2_ranges[2]++;
                else if (t.value2 inside {[200:210]}) value2_ranges[3]++;
            end
            
            // Verify value3 constraints
            if (t.value3 inside {[5:15]}) begin
                $display("ERROR: value3 in excluded range [5:15] (value3=%0d)", t.value3);
                violations++;
            end
            
            if (!(t.value3 inside {[0:50]})) begin
                $display("ERROR: value3 not in [0:50] (value3=%0d)", t.value3);
                violations++;
            end
            
            // Verify array1 elements
            foreach(t.array1[i]) begin
                if (!(t.array1[i] inside {[1:10]})) begin
                    $display("ERROR: array1[%0d] not in [1:10] (value=%0d)", i, t.array1[i]);
                    violations++;
                end
            end
            
            if (violations == 0) pass_count++;
        end
        
        $display("\nPassed: %0d/%0d samples", pass_count, N_SAMPLES);
        
        // Display statistics
        $display("\nValue1 distribution:");
        foreach (value1_counts[val]) begin
            $display("  %0d: %0d times (%.2f%%)", val, value1_counts[val], 
                     100.0 * value1_counts[val] / N_SAMPLES);
        end
        
        $display("\nValue2 distribution:");
        $display("  [0:10]:    %0d times (%.2f%%)", value2_ranges[0], 100.0 * value2_ranges[0] / N_SAMPLES);
        $display("  50:        %0d times (%.2f%%)", value2_ranges[1], 100.0 * value2_ranges[1] / N_SAMPLES);
        $display("  100:       %0d times (%.2f%%)", value2_ranges[2], 100.0 * value2_ranges[2] / N_SAMPLES);
        $display("  [200:210]: %0d times (%.2f%%)", value2_ranges[3], 100.0 * value2_ranges[3] / N_SAMPLES);
        pass_count = 0; // Reset for next test
    endtask

endmodule