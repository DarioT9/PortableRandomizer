// Enum definitions outside the class
typedef enum {RED, GREEN, BLUE, YELLOW} color_t;

typedef enum int {
  IDLE = 0,
  ACTIVE = 1,
  BUSY = 5,
  ERROR = 10
} state_t;

class EnumTest;
  rand color_t color;
  rand state_t state;
  rand int value;
  
  constraint c_enum {
    // Constraint on enum
    color != RED;
    color != YELLOW;
    
    // State constraints
    state != ERROR;
    
    // Simple value constraint
    value >= 0;
    value <= 100;
  }
endclass : EnumTest

module test_enum_constraints;

    import "DPI-C" function int getRandom(
        string signal_path,
        int unsigned seed
    );

    import "DPI-C" function void randomizerCleanup();

    static longint unsigned seed = $get_initial_random_seed();

    EnumTest t = new();

    // Test parameters
    int unsigned N_SAMPLES = 10000;
    int pass_count_custom = 0;
    int pass_count_native = 0;
    
    // Statistics for enum distribution
    int color_count_custom[4];  // RED, GREEN, BLUE, YELLOW
    int color_count_native[4];
    int state_count_custom[4];  // IDLE, ACTIVE, BUSY, ERROR
    int state_count_native[4];

    initial begin
        $display("========================================================");
        $display("   ENUM CONSTRAINTS TEST");
        $display("========================================================");

        // Initialize counters
        foreach(color_count_custom[i]) color_count_custom[i] = 0;
        foreach(color_count_native[i]) color_count_native[i] = 0;
        foreach(state_count_custom[i]) state_count_custom[i] = 0;
        foreach(state_count_native[i]) state_count_native[i] = 0;

        // Test with custom randomizer
        run_test(1'b0, pass_count_custom, color_count_custom, state_count_custom);
        
        // Test with native randomize
        run_test(1'b1, pass_count_native, color_count_native, state_count_native);
        
        // Display results
        display_results();
        
        randomizerCleanup();
        $finish;
    end

    task automatic run_test(
        bit use_builtin, 
        ref int pass_count,
        ref int color_count[4],
        ref int state_count[4]
    );
        int violations = 0;
        
        if (use_builtin)
            $display("\n=== TESTING randomize() ===");
        else
            $display("\n=== TESTING getRandom() ===");
        
        repeat (N_SAMPLES) begin
            if (use_builtin) begin
                assert(t.randomize());
            end else begin
                assert(getRandom("test_enum_constraints.t", seed));
            end
            
            // Update statistics
            case (t.color)
                RED:    color_count[0]++;
                GREEN:  color_count[1]++;
                BLUE:   color_count[2]++;
                YELLOW: color_count[3]++;
            endcase
            
            case (t.state)
                IDLE:   state_count[0]++;
                ACTIVE: state_count[1]++;
                BUSY:   state_count[2]++;
                ERROR:  state_count[3]++;
            endcase
            
            // Verify all constraints
            violations = 0;
            
            // Check: color != RED
            if (t.color == RED) begin
                $display("ERROR: color != RED violated (color=%s)", t.color.name());
                violations++;
            end
            
            // Check: color != YELLOW
            if (t.color == YELLOW) begin
                $display("ERROR: color != YELLOW violated (color=%s)", t.color.name());
                violations++;
            end
            
            // Check: state != ERROR
            if (t.state == ERROR) begin
                $display("ERROR: state != ERROR violated (state=%s)", t.state.name());
                violations++;
            end
            
            // Check: value >= 0
            if (!(t.value >= 0)) begin
                $display("ERROR: value >= 0 violated (value=%0d)", t.value);
                violations++;
            end
            
            // Check: value <= 100
            if (!(t.value <= 100)) begin
                $display("ERROR: value <= 100 violated (value=%0d)", t.value);
                violations++;
            end
            
            if (violations == 0) pass_count++;
        end
        
        $display("Passed: %0d/%0d samples", pass_count, N_SAMPLES);
    endtask

    task automatic display_results();
        real custom_pct, native_pct;
        
        $display("\n========================================================");
        $display("   RESULTS");
        $display("========================================================");
        
        // Overall pass rate
        $display("\n=== Constraint Satisfaction ===");
        $display("Custom randomizer: %0d/%0d samples passed (%.2f%%)", 
                pass_count_custom, N_SAMPLES, 
                (pass_count_custom * 100.0) / N_SAMPLES);
        $display("Native randomize:  %0d/%0d samples passed (%.2f%%)", 
                pass_count_native, N_SAMPLES,
                (pass_count_native * 100.0) / N_SAMPLES);
        
        // Color distribution
        $display("\n=== Color Distribution ===");
        $display("(Expected: RED=0%%, GREEN~50%%, BLUE~50%%, YELLOW=0%%)");
        $display("Color      | Custom        | Native");
        $display("-----------|---------------|---------------");
        $display("RED        | %5d (%5.2f%%) | %5d (%5.2f%%)", 
                color_count_custom[0], (color_count_custom[0] * 100.0) / N_SAMPLES,
                color_count_native[0], (color_count_native[0] * 100.0) / N_SAMPLES);
        $display("GREEN      | %5d (%5.2f%%) | %5d (%5.2f%%)", 
                color_count_custom[1], (color_count_custom[1] * 100.0) / N_SAMPLES,
                color_count_native[1], (color_count_native[1] * 100.0) / N_SAMPLES);
        $display("BLUE       | %5d (%5.2f%%) | %5d (%5.2f%%)", 
                color_count_custom[2], (color_count_custom[2] * 100.0) / N_SAMPLES,
                color_count_native[2], (color_count_native[2] * 100.0) / N_SAMPLES);
        $display("YELLOW     | %5d (%5.2f%%) | %5d (%5.2f%%)", 
                color_count_custom[3], (color_count_custom[3] * 100.0) / N_SAMPLES,
                color_count_native[3], (color_count_native[3] * 100.0) / N_SAMPLES);
        
        // State distribution
        $display("\n=== State Distribution ===");
        $display("(Expected: IDLE~33%%, ACTIVE~33%%, BUSY~33%%, ERROR=0%%)");
        $display("State      | Custom        | Native");
        $display("-----------|---------------|---------------");
        $display("IDLE       | %5d (%5.2f%%) | %5d (%5.2f%%)", 
                state_count_custom[0], (state_count_custom[0] * 100.0) / N_SAMPLES,
                state_count_native[0], (state_count_native[0] * 100.0) / N_SAMPLES);
        $display("ACTIVE     | %5d (%5.2f%%) | %5d (%5.2f%%)", 
                state_count_custom[1], (state_count_custom[1] * 100.0) / N_SAMPLES,
                state_count_native[1], (state_count_native[1] * 100.0) / N_SAMPLES);
        $display("BUSY       | %5d (%5.2f%%) | %5d (%5.2f%%)", 
                state_count_custom[2], (state_count_custom[2] * 100.0) / N_SAMPLES,
                state_count_native[2], (state_count_native[2] * 100.0) / N_SAMPLES);
        $display("ERROR      | %5d (%5.2f%%) | %5d (%5.2f%%)", 
                state_count_custom[3], (state_count_custom[3] * 100.0) / N_SAMPLES,
                state_count_native[3], (state_count_native[3] * 100.0) / N_SAMPLES);
        
        // Value range check
        $display("\n=== Value Constraint ===");
        $display("All values should be in range [0:100]");
        
        // Final verdict
        $display("\n========================================================");
        if (pass_count_custom == N_SAMPLES && pass_count_native == N_SAMPLES) begin
            $display("TEST PASSED: All enum constraints satisfied");
            
            // Check that RED and YELLOW never appeared
            if (color_count_custom[0] == 0 && color_count_native[0] == 0) begin
                $display("Constraint 'color != RED' correctly enforced");
            end else begin
                $display("WARNING: RED appeared despite constraint");
            end
            
            if (color_count_custom[3] == 0 && color_count_native[3] == 0) begin
                $display("Constraint 'color != YELLOW' correctly enforced");
            end else begin
                $display("WARNING: YELLOW appeared despite constraint");
            end
            
            // Check that ERROR never appeared
            if (state_count_custom[3] == 0 && state_count_native[3] == 0) begin
                $display("Constraint 'state != ERROR' correctly enforced");
            end else begin
                $display("WARNING: ERROR appeared despite constraint");
            end
            
        end else begin
            $display("TEST FAILED: Some constraints violated");
        end
        $display("========================================================");
    endtask

endmodule